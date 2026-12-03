#include "halley/graphics/render_target/render_graph_node.h"

#include "halley/support/assert.h"

#include "halley/graphics/render_target/render_graph.h"
#include "halley/api/video_api.h"
#include "halley/graphics/render_context.h"
#include "halley/graphics/texture.h"
#include "halley/graphics/material/material.h"
#include "halley/graphics/material/material_definition.h"
#include "halley/graphics/render_target/render_target.h"
#include "halley/graphics/render_target/render_target_texture.h"
#include "halley/graphics/sprite/sprite.h"
#include "halley/support/debug.h"
#include "halley/utils/algorithm.h"

using namespace Halley;

RenderGraphNode::RenderGraphNode(const RenderGraphNodeDefinition& definition)
	: id(definition.getSettings().getType() == ConfigNodeType::Map ? definition.getSettings()["name"].asString("") : "")
	, method(fromString<RenderGraphMethod>(definition.getType()))
{
	for (const auto& pin: definition.getPinConfiguration()) {
		if (pin.direction == GraphNodePinDirection::Input) {
			inputPins.emplace_back().type = static_cast<RenderGraphElementType>(pin.type);
		} else {
			outputPins.emplace_back().type = static_cast<RenderGraphElementType>(pin.type);
		}
	}
	generateBypassInputPins();
	
	const auto& pars = definition.getSettings();

	if (method == RenderGraphMethod::Paint) {
		prePaintMethodId = pars["prePaintMethodId"].asString("");
		postPaintMethodId = pars["postPaintMethodId"].asString("");
		paintMasks = pars["paintMasks"].asVector<SpriteMaskBase>({});
		skipIfNothingToDraw = pars["skipIfNothingToDraw"].asBool(false);
		filteringOnOwnRenderTarget = pars["filteringOnOwnRenderTarget"].asBool(false);

		cameraId = pars["cameraId"].asString();

		if (pars.hasKey("colourClear")) {
			colourClear = Colour4f::fromString(pars["colourClear"].asString());
		}
		if (pars.hasKey("depthClear")) {
			depthClear = pars["depthClear"].asFloat();
		}
		if (pars.hasKey("stencilClear")) {
			stencilClear = gsl::narrow_cast<uint8_t>(pars["stencilClear"].asInt());
		}
	} else if (method == RenderGraphMethod::Overlay || method == RenderGraphMethod::Filter) {
		overlayFilterMethod = definition.getMaterial()->createMaterial();

		if (pars.hasKey("variables")) {
			for (const auto& [key, value] : pars["variables"].asMap()) {
				variables.emplace_back(Variable{ key, ConfigNode(value) });
			}
		}

		if (method == RenderGraphMethod::Overlay) {
			if (pars.hasKey("colourClear")) {
				colourClear = Colour4f::fromString(pars["colourClear"].asString());
			}
			if (pars.hasKey("depthClear")) {
				depthClear = pars["depthClear"].asFloat();
			}
			if (pars.hasKey("stencilClear")) {
				stencilClear = gsl::narrow_cast<uint8_t>(pars["stencilClear"].asInt());
			}
		}
	} else if (method == RenderGraphMethod::RenderToTexture) {
		currentSize = pars["renderSize"].asVector2i();
		enabledOnDemand = pars["enableOnDemand"].asBool(false);
		enabled = !enabledOnDemand;
	}
}

void RenderGraphNode::startRender()
{
	if (curBypass != bypass) {
		curBypass = bypass;
		renderTarget.reset();
	}
	if (enabledOnDemand && enabled) {
		++framesSinceDemanded;
		if (framesSinceDemanded >= 2) {
			enabled = false;
		}
	}
	activeInCurrentPass = false;
	ownRenderTarget = false;
	canForwardRenderTarget = false;
	depsLeft = 0;
	reuseRenderTarget = nullptr;
}

void RenderGraphNode::prepareDependencyGraph(VideoAPI& video, std::optional<Vector2i> targetSize)
{
	activeInCurrentPass = true;
	
	// Reset if render size changed
	if (targetSize && method != RenderGraphMethod::RenderToTexture) {
		if (currentSize != *targetSize) {
			currentSize = *targetSize;
			renderTarget.reset();
		}
	}

	for (auto& input: getInputPins()) {
		prepareInputPin(input, video, currentSize);
	}
}

void RenderGraphNode::prepareInputPin(InputPin& input, VideoAPI& video, Vector2i targetSize)
{
	for (const auto& inputNode: input.others) {
		// Skip if other node is not enabled
		if (!inputNode.node->enabled) {
			continue;
		}

		// Skip if dependencies are ignored for this node
		if (input.type == RenderGraphElementType::Dependency && ignoreDependencies) {
			continue;
		}

		// Connected to another node
		++depsLeft;

		if (input.type != RenderGraphElementType::Dependency && inputNode.node->activeInCurrentPass) {
			if (inputNode.node->currentSize != targetSize) {
				throw Exception("Mismatched target sizes: current node (\"" + id + "\") has size " + toString(targetSize) 
					+ ", input (\"" + inputNode.node->id + "\") has size " + inputNode.node->currentSize, HalleyExceptions::Graphics);
			}
		} else {
			inputNode.node->prepareDependencyGraph(video, targetSize);
		}
	}
}

void RenderGraphNode::determineIfCanForwardRenderTarget()
{
	size_t numColourBufferOutputs = 0;
	size_t numDepthStencilBufferOutputs = 0;

	for (const auto& outputPin: outputPins) {
		for (const auto& otherNode: outputPin.others) {
			if (otherNode.node && otherNode.node->activeInCurrentPass) {
				if (outputPin.type == RenderGraphElementType::ColourBuffer) {
					++numColourBufferOutputs;
				} else if (outputPin.type == RenderGraphElementType::DepthStencilBuffer) {
					++numDepthStencilBufferOutputs;
				}
			}
		}
	}

	canForwardRenderTarget = numColourBufferOutputs == 1 && numDepthStencilBufferOutputs == 1;
}

void RenderGraphNode::determineIfNeedsRenderTarget()
{
	reuseRenderTarget = nullptr;
	if (!activeInCurrentPass) {
		ownRenderTarget = false;
		return;
	}

	// Check if it can reuse render target
	RenderGraphNode* colourInput = nullptr;
	RenderGraphNode* depthStencilInput = nullptr;

	for (const auto& inputPin: getInputPins()) {
		for (const auto& other: inputPin.others) {
			if (auto* inputNode = other.node) {
				if (inputPin.type == RenderGraphElementType::ColourBuffer) {
					colourInput = inputNode;
				} else if (inputPin.type == RenderGraphElementType::DepthStencilBuffer) {
					depthStencilInput = inputNode;
				}
			}
		}
	}

	const bool isOutput = method == RenderGraphMethod::Output;
	// Filters sample their colour input, so they can't render into the same target
	const bool samplesColourInput = method == RenderGraphMethod::Filter && !curBypass;
	if (colourInput == depthStencilInput && colourInput != nullptr && colourInput->canForwardRenderTarget && !isOutput && !samplesColourInput) {
		reuseRenderTarget = colourInput;
	}

	ownRenderTarget = !reuseRenderTarget && !isOutput;
}

std::shared_ptr<TextureRenderTarget> RenderGraphNode::getRenderTarget(VideoAPI& video)
{
	if (ownRenderTarget) {
		if (!renderTarget) {
			renderTarget = video.createTextureRenderTarget();
		}
	} else if (reuseRenderTarget) {
		renderTarget = reuseRenderTarget->getRenderTarget(video);
	}
	return renderTarget;
}

ResourceMemoryUsage RenderGraphNode::getMemoryUsage() const
{
	ResourceMemoryUsage result = { sizeof(*this), 0 };
	if (ownRenderTarget && renderTarget) {
		result += renderTarget->getMemoryUsage();
	}
	return result;
}

Vector<RenderGraphNode::InputPin>& RenderGraphNode::getInputPins()
{
	return curBypass ? bypassInputPins : inputPins;
}

const Vector<RenderGraphNode::InputPin>& RenderGraphNode::getInputPins() const
{
	return curBypass ? bypassInputPins : inputPins;
}

void RenderGraphNode::generateBypassInputPins()
{
	bypassInputPins.resize(2);
	bypassInputPins[0] = {};
	bypassInputPins[1] = {};

	for (auto& input: inputPins) {
		for (auto& other: input.others) {
			auto& output = other.node->outputPins[other.otherId];
			if (output.type == RenderGraphElementType::ColourBuffer) {
				bypassInputPins[0] = InputPin{ RenderGraphElementType::ColourBuffer, Vector<OtherPin>{ other }, {}};
			} else if (output.type == RenderGraphElementType::DepthStencilBuffer) {
				bypassInputPins[1] = InputPin{ RenderGraphElementType::DepthStencilBuffer, Vector<OtherPin>{ other }, {}};
			}
		}
	}
}

void RenderGraphNode::resetTextures()
{
	renderTarget.reset();
	filterColourTexture.reset();
	for (auto& input: inputPins) {
		input.texture.reset();
	}
	for (auto& input: bypassInputPins) {
		input.texture.reset();
	}
}

std::shared_ptr<Texture> RenderGraphNode::makeTexture(VideoAPI& video, RenderGraphElementType type)
{
	HalleyAssertDev(type == RenderGraphElementType::ColourBuffer || type == RenderGraphElementType::DepthStencilBuffer);

	const auto size = getTextureSize();
	auto texture = video.createTexture(size);
	texture->setAssetId("renderGraph/" + id + "/" + (type == RenderGraphElementType::ColourBuffer ? "colour" : "depthStencil"));

	auto desc = TextureDescriptor(size, type == RenderGraphElementType::ColourBuffer ? TextureFormat::RGBA : TextureFormat::Depth);
	desc.isRenderTarget = true;
	desc.isDepthStencil = type == RenderGraphElementType::DepthStencilBuffer;
	desc.useFiltering = filteringOnOwnRenderTarget;
	texture->load(std::move(desc));

	return texture;
}

void RenderGraphNode::updateTexture(std::shared_ptr<Texture> texture, RenderGraphElementType type)
{
	auto desc = TextureDescriptor(getTextureSize(), type == RenderGraphElementType::ColourBuffer ? TextureFormat::RGBA : TextureFormat::Depth);
	desc.isRenderTarget = true;
	desc.isDepthStencil = type == RenderGraphElementType::DepthStencilBuffer;
	desc.useFiltering = filteringOnOwnRenderTarget;
	texture->load(std::move(desc));
}

Vector2i RenderGraphNode::getTextureSize() const
{
	return Vector2i::max(currentSize, Vector2i(4, 4));
}

void RenderGraphNode::render(const RenderGraph& graph, VideoAPI& video, const RenderContext& rc, Vector<RenderGraphNode*>& renderQueue)
{
	const auto stack = StackDebugTrace("id", id);

	prepareTextures(video, rc);
	renderNode(graph, rc);
	notifyOutputs(renderQueue);
}

void RenderGraphNode::prepareTextures(VideoAPI& video, const RenderContext& rc)
{
	getRenderTarget(video);

	// A filter samples its colour input in its material, so it renders into its own colour texture rather than the incoming one
	const bool ownColourTarget = method == RenderGraphMethod::Filter && !curBypass;

	bool updated = false;
	if (!reuseRenderTarget) {
		int colourIdx = 0;
		for (auto& input: getInputPins()) {
			if (renderTarget) {
				const bool useOwnColour = ownColourTarget && input.type == RenderGraphElementType::ColourBuffer;
				auto& attachment = useOwnColour ? filterColourTexture : input.texture;

				// Create Colour/DepthStencil textures for render target, if needed
				if ((input.others.empty() || useOwnColour) && (input.type == RenderGraphElementType::ColourBuffer || input.type == RenderGraphElementType::DepthStencilBuffer)) {
					if (!attachment) {
						updated = true;
						attachment = makeTexture(video, input.type);
					} else {
						if (attachment->getSize() != getTextureSize()) {
							updated = true;
							updateTexture(attachment, input.type);
						}
					}
				}

				// Assign textures to render target
				if (input.type == RenderGraphElementType::ColourBuffer) {
					renderTarget->setTarget(colourIdx, attachment);
					++colourIdx;
				} else if (input.type == RenderGraphElementType::DepthStencilBuffer) {
					renderTarget->setDepthTexture(attachment);
				}
			} else {
				// No render target, copy instead
				if (input.type == RenderGraphElementType::ColourBuffer && input.texture) {
					renderNodeBlitTexture(input.texture, rc);
				}
			}
		}
	}

	if (updated) {
		nothingToDrawFrames = 0;
	}
}

void RenderGraphNode::renderNode(const RenderGraph& graph, const RenderContext& rc)
{
	if (curBypass) {
		return;
	}
	if (method == RenderGraphMethod::Paint) {
		renderNodePaintMethod(graph, rc);
	} else if (method == RenderGraphMethod::Overlay) {
		renderNodeOverlayMethod(graph, rc);
	} else if (method == RenderGraphMethod::Filter) {
		renderNodeFilterMethod(graph, rc);
	} else if (method == RenderGraphMethod::ImageOutput) {
		renderNodeImageOutputMethod(graph, rc);
	}
}

void RenderGraphNode::renderNodePaintMethod(const RenderGraph& graph, const RenderContext& rc)
{
	if (skipIfNothingToDraw && !graph.checkDraw(paintMasks, prePaintMethodId, postPaintMethodId)) {
		++nothingToDrawFrames;
	} else {
		nothingToDrawFrames = 0;
		//Logger::logDev("Drawing " + id, true);
	}
	if (nothingToDrawFrames >= 2) {
		//Logger::logDev("Skipping drawing " + id, true);
		// Always do at least one more frame after nothing to draw, to clear the buffer
		return;
	}
	
	if (const auto* camera = graph.tryGetCamera(cameraId)) {
		getTargetRenderContext(rc).with(*camera).bind([this, &graph] (Painter& painter)
		{
			painter.pushDebugGroup(id);

			if (colourClear || depthClear || stencilClear) {
				painter.clear(colourClear, depthClear, stencilClear);
			}

			if (const auto* prePaintMethod = graph.tryGetPaintMethod(prePaintMethodId)) {
				(*prePaintMethod)(painter);
			}

			for (auto mask: paintMasks) {
				graph.draw(mask, painter);
			}

			if (const auto* postPaintMethod = graph.tryGetPaintMethod(postPaintMethodId)) {
				(*postPaintMethod)(painter);
			}

			painter.popDebugGroup();
		});
	} else {
		if (colourClear || depthClear || stencilClear) {
			getTargetRenderContext(rc).bind([this] (Painter& painter)
			{
				painter.pushDebugGroup(id);
				painter.clear(colourClear, depthClear, stencilClear);
				painter.popDebugGroup();
			});
		}
	}
}

void RenderGraphNode::renderNodeOverlayMethod(const RenderGraph& graph, const RenderContext& rc)
{
	const auto& texs = overlayFilterMethod->getDefinition().getTextures();
	size_t idx = 0;
	for (auto& input: getInputPins()) {
		if (input.type == RenderGraphElementType::Texture) {
			overlayFilterMethod->set(texs.at(idx++).name, input.texture);
		}
	}

	for (const auto& variable: variables) {
		graph.applyVariable(*overlayFilterMethod, variable.name, variable.value);
	}

	const auto camera = Camera(Vector2f(currentSize) * 0.5f);
	getTargetRenderContext(rc).with(camera).bind([this] (Painter& painter)
	{
		painter.pushDebugGroup(id);
		if (colourClear || depthClear || stencilClear) {
			painter.clear(colourClear, depthClear, stencilClear);
		}
		const auto& tex = overlayFilterMethod->getTexture(0);
		Sprite()
			.setMaterial(overlayFilterMethod)
			.setSize(Vector2f(currentSize))
			.setTexRect(Rect4f(Vector2f(), Vector2f(currentSize) / Vector2f(tex->getSize())))
			.draw(painter);
		painter.popDebugGroup();
	});
}

void RenderGraphNode::renderNodeFilterMethod(const RenderGraph& graph, const RenderContext& rc)
{
	const auto& texs = overlayFilterMethod->getDefinition().getTextures();
	size_t idx = 0;
	for (auto& input: getInputPins()) {
		if (input.type == RenderGraphElementType::ColourBuffer || input.type == RenderGraphElementType::Texture) {
			overlayFilterMethod->set(texs.at(idx++).name, input.texture);
		}
	}

	for (const auto& variable: variables) {
		graph.applyVariable(*overlayFilterMethod, variable.name, variable.value);
	}

	const auto camera = Camera(Vector2f(currentSize) * 0.5f);
	getTargetRenderContext(rc).with(camera).bind([this] (Painter& painter)
	{
		painter.pushDebugGroup(id);
		const auto& tex = overlayFilterMethod->getTexture(0);
		Sprite()
			.setMaterial(overlayFilterMethod)
			.setSize(Vector2f(currentSize))
			.setTexRect(Rect4f(Vector2f(), Vector2f(currentSize) / Vector2f(tex->getSize())))
			.draw(painter);
		painter.popDebugGroup();
	});
}

void RenderGraphNode::renderNodeImageOutputMethod(const RenderGraph& graph, const RenderContext& rc)
{
	const auto srcTexture = getInputPins().at(0).texture;
	if (srcTexture) {
		auto* img = graph.getImageOutputForNode(id, srcTexture->getSize());
		if (img) {
			getTargetRenderContext(rc).bind([=, this] (Painter& painter)
			{
				painter.pushDebugGroup(id);
				srcTexture->copyToImage(painter, *img);
				painter.popDebugGroup();
			});
			graph.notifyImage(id);
		}
	}
}

void RenderGraphNode::renderNodeBlitTexture(std::shared_ptr<const Texture> texture, const RenderContext& rc)
{
	getTargetRenderContext(rc).bind([=, this] (Painter& painter)
	{
		painter.pushDebugGroup(id);
		painter.blitTexture(texture);
		painter.popDebugGroup();
	});
}

RenderContext RenderGraphNode::getTargetRenderContext(const RenderContext& rc) const
{
	if (renderTarget) {
		HalleyAssertDev(renderTarget->hasColourBuffer(0));
		return rc.with(*renderTarget);
	} else {
		return rc;
	}
}

void RenderGraphNode::notifyOutputs(Vector<RenderGraphNode*>& renderQueue)
{
	std::shared_ptr<Texture> colour;
	std::shared_ptr<Texture> depthStencil;
	if (renderTarget) {
		colour = renderTarget->getTexture(0);
		depthStencil = renderTarget->getDepthTexture();
	} else {
		for (const auto& input: getInputPins()) {
			if (input.type == RenderGraphElementType::ColourBuffer) {
				colour = input.texture;
			} else if (input.type == RenderGraphElementType::DepthStencilBuffer) {
				depthStencil = input.texture;
			}
		}
	}

	uint8_t outputN = 0;
	for (const auto& output: outputPins) {
		std::shared_ptr<Texture> texture;
		if (output.type == RenderGraphElementType::ColourBuffer || output.type == RenderGraphElementType::Texture) {
			texture = colour;
		} else if (output.type == RenderGraphElementType::DepthStencilBuffer) {
			texture = depthStencil;
		}
		
		for (const auto& other: output.others) {
			if (other.node->activeInCurrentPass) {
				// TODO: copy when needed
				if (other.node->inputPins[other.otherId].type != RenderGraphElementType::Dependency) {
					other.node->inputPins[other.otherId].texture = texture;
				}

				for (auto& otherInput: other.node->bypassInputPins) {
					if (!otherInput.others.empty() && otherInput.others[0].node == this && otherInput.others[0].otherId == outputN) {
						otherInput.texture = texture;
					}
				}
				
				if (--other.node->depsLeft == 0) {
					renderQueue.push_back(other.node);
				}
			}
		}
		++outputN;
	}
}

void RenderGraphNode::connectInput(uint8_t inputPin, RenderGraphNode& node, uint8_t outputPin)
{
	auto& input = inputPins.at(inputPin);
	auto& output = node.outputPins.at(outputPin);

	if (input.type != output.type && input.type != RenderGraphElementType::Texture) {
		throw Exception("Incompatible pin types in RenderGraph.", HalleyExceptions::Graphics);
	}

	input.others.push_back({ &node, outputPin });
	output.others.push_back({ this, inputPin });
	generateBypassInputPins();
}

void RenderGraphNode::disconnectInput(uint8_t inputPin)
{
	auto& pin = inputPins.at(inputPin);
	for (auto& other : pin.others) {
		auto* otherNode = other.node;
		auto& outputPin = otherNode->outputPins.at(other.otherId);
		std_ex::erase_if(outputPin.others, [=, this](const OtherPin& o) { return o.node == this; });
	}
	pin.others = {};
	generateBypassInputPins();
}

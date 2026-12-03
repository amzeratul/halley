#include "halley/graphics/render_target/render_graph.h"
#include "halley/api/video_api.h"
#include "halley/graphics/render_context.h"
#include "halley/graphics/material/material.h"
#include "halley/graphics/render_target/render_graph_definition.h"
#include "halley/graphics/render_target/render_graph_node.h"
#include "halley/graphics/render_target/render_target.h"
#include "halley/graphics/sprite/sprite.h"
#include "halley/support/logger.h"
#include "halley/utils/algorithm.h"

using namespace Halley;

RenderGraph::RenderGraph()
{
}

RenderGraph::RenderGraph(std::shared_ptr<const RenderGraphDefinition> def)
{
	loadDefinition(std::move(def));
}

void RenderGraph::loadDefinition(std::shared_ptr<const RenderGraphDefinition> definition)
{
	nodes.clear();
	nodeMap.clear();
	
	graphDefinition = std::move(definition);
	lastDefinitionVersion = graphDefinition->getAssetVersion();
	
	for (const auto& nodeDefinition: graphDefinition->getNodes()) {
		addNode(nodeDefinition.getId(), std::make_unique<RenderGraphNode>(nodeDefinition));
	}

	for (const auto& nodeDefinition : graphDefinition->getNodes()) {
		const auto& pins = nodeDefinition.getPins();
		const auto& pinTypes = nodeDefinition.getPinConfiguration();

		for (size_t i = 0; i < pins.size(); ++i) {
			const auto& pin = pins[i];

			if (pinTypes[i].direction == GraphNodePinDirection::Output) {
				for (const auto& connection : pin.connections) {
					if (connection.dstNode) {
						const auto& dstNodeDefinition = graphDefinition->getNodes()[*connection.dstNode];

						auto* from = getNode(nodeDefinition.getId());
						auto* to = getNode(*connection.dstNode);
						
						to->connectInput(dstNodeDefinition.getPinIndex(connection.dstPin, GraphNodePinDirection::Input), *from, nodeDefinition.getPinIndex(static_cast<GraphPinId>(i), GraphNodePinDirection::Output));
					}
				}
			}
		}
	}

	std::optional<String> defaultOutput;
	for (const auto& node: nodes) {
		if (!defaultOutput && node->method == RenderGraphMethod::Output) {
			defaultOutput = node->id;
			break;
		}
	}
	if (defaultOutput) {
		setRemapOutputNode(*defaultOutput);
	}
}

void RenderGraph::update()
{
	// Hot-reload
	if (graphDefinition && graphDefinition->getAssetVersion() != lastDefinitionVersion) {
		loadDefinition(graphDefinition);
	}
}

void RenderGraph::addNode(GraphNodeId id, std::unique_ptr<RenderGraphNode> srcNode)
{
	if (nodeMap.find(id) != nodeMap.end()) {
		throw Exception("Duplicate id \"" + toString(int(id)) + "\" in RenderGraph.", HalleyExceptions::Graphics);
	}
	
	auto& node = nodes.emplace_back(std::move(srcNode));
	if (const auto iter = userNodeSizes.find(node->id); iter != userNodeSizes.end()) {
		node->currentSize = iter->second;
	}

	nodeMap[id] = nodes.back().get();
}

RenderGraphNode* RenderGraph::getNode(GraphNodeId id)
{
	return nodeMap.at(id);
}

RenderGraphNode* RenderGraph::tryGetNode(const String& id)
{
	for (auto& node: nodes) {
		if (node->id == id) {
			return node.get();
		}
	}
	return nullptr;
}

void RenderGraph::render(const RenderContext& rc, VideoAPI& video, std::optional<Vector2i> requestedRenderSize)
{
	const auto renderSize = requestedRenderSize.value_or(rc.getDefaultRenderTarget().getViewPort().getSize());
	if (lastRenderSize != renderSize) {
		lastRenderSize = renderSize;
		unloadTextures();
	}

	update();
	processUpdateRequests();

	for (auto& node: nodes) {
		node->startRender();
	}

	for (auto& node: nodes) {
		if (node->enabled) {
			if (node->method == RenderGraphMethod::Output
				|| (node->method == RenderGraphMethod::ImageOutput && std_ex::contains(imageOutputCallbacks, node->id))) {
				node->prepareDependencyGraph(video, renderSize);
			}
		}
	}

	for (auto& node: nodes) {
		node->determineIfCanForwardRenderTarget();
	}
	for (auto& node: nodes) {
		node->determineIfNeedsRenderTarget();
	}
	
	Vector<RenderGraphNode*> renderQueue;
	renderQueue.reserve(nodes.size());
	for (auto& node: nodes) {
		if (node->activeInCurrentPass && node->depsLeft == 0) {
			renderQueue.push_back(node.get());
		}
	}

	for (size_t i = 0; i < renderQueue.size(); ++i) {
		renderQueue[i]->render(*this, video, rc, renderQueue);
	}

	RenderContext(rc).bind([] (Painter& painter)
	{
		painter.flush();
	});

	pushRenderResults();
}

void RenderGraph::processUpdateRequests()
{
	auto lock = UniqueLock(mutex);
	for (auto& requested: requestedThisFrame) {
		auto targetNode = tryGetNode(requested);
		if (targetNode && targetNode->enabledOnDemand) {
			targetNode->enabled = true;
			targetNode->framesSinceDemanded = 0;
		}
	}
	requestedThisFrame.clear();
}

void RenderGraph::pushRenderResults()
{
	auto lock = UniqueLock(mutex);
	outputTextures.clear();
	for (auto& node: nodes) {
		if (!node->id.isEmpty() && node->method == RenderGraphMethod::RenderToTexture && !node->inputPins.empty()) {
			if (const auto& tex = node->inputPins[0].texture) {
				outputTextures[node->id] = tex;
			}
		}
	}
}

void RenderGraph::clearCameras()
{
	cameras.clear();
}

const Camera* RenderGraph::tryGetCamera(std::string_view id) const
{
	const auto iter = cameras.find(id);
	if (iter != cameras.end()) {
		return &iter->second;
	} else {
		return nullptr;
	}
}

void RenderGraph::setCamera(std::string_view id, const Camera& camera)
{
	cameras[id] = camera;
}

void RenderGraph::setDrawCallback(DrawCallback callback)
{
	drawCallback = std::move(callback);
}

void RenderGraph::setCheckDrawCallback(CheckDrawCallback callback)
{
	checkDrawCallback = std::move(callback);
}

void RenderGraph::draw(SpriteMaskBase mask, Painter& painter) const
{
	if (drawCallback) {
		drawCallback(mask, painter);
	}
}

bool RenderGraph::checkDraw(gsl::span<const SpriteMaskBase> masks, std::string_view preDraw, std::string_view postDraw) const
{
	const bool hasMaskDraw = !masks.empty() && (!checkDrawCallback || checkDrawCallback(masks));
	const bool hasPreDraw = checkDraw(preDraw);
	const bool hasPostDraw = checkDraw(postDraw);

	return hasMaskDraw || hasPreDraw || hasPostDraw;
}

bool RenderGraph::checkDraw(std::string_view id) const
{
	if (id.empty()) {
		return false;
	}
	const auto iter = checkPaintMethods.find(id);
	if (iter != checkPaintMethods.end()) {
		return iter->second();
	}
	return true;
}

const RenderGraph::PaintMethod* RenderGraph::tryGetPaintMethod(std::string_view id) const
{
	if (id.empty()) {
		return nullptr;
	}
	const auto iter = paintMethods.find(id);
	if (iter != paintMethods.end()) {
		return &iter->second;
	} else {
		return nullptr;
	}
}

void RenderGraph::setPaintMethod(std::string_view id, PaintMethod method, CheckPaintMethod checkPaintMethod)
{
	paintMethods[id] = std::move(method);
	if (checkPaintMethod) {
		checkPaintMethods[id] = std::move(checkPaintMethod);
	}
}

void RenderGraph::applyVariable(Material& material, const String& name, const ConfigNode& value) const
{
	if (value.getType() == ConfigNodeType::String) {
		if (const auto iter = variables.find(value.asString()); iter != variables.end()) {
			iter->second.apply(material, name);
		} else {
			Logger::logWarning("RenderGraph variable not set: \"" + value.asString() + "\"", true);
		}
	} else if (value.getType() == ConfigNodeType::Float) {
		material.set(name, value.asFloat());
	} else if (value.getType() == ConfigNodeType::Int) {
		material.set(name, value.asInt());
	}
}

void RenderGraph::setVariable(std::string_view name, float value)
{
	variables[name] = value;
}

void RenderGraph::setVariable(std::string_view name, Vector2f value)
{
	variables[name] = value;
}

void RenderGraph::setVariable(std::string_view name, Vector3f value)
{
	variables[name] = value;
}

void RenderGraph::setVariable(std::string_view name, Vector4f value)
{
	variables[name] = value;
}

void RenderGraph::setVariable(std::string_view name, Colour4f value)
{
	variables[name] = value;
}

void RenderGraph::setVariable(std::string_view name, int value)
{
	variables[name] = value;
}

void RenderGraph::setVariable(std::string_view name, Vector2i value)
{
	variables[name] = value;
}

void RenderGraph::setVariable(std::string_view name, Vector3i value)
{
	variables[name] = value;
}

void RenderGraph::setVariable(std::string_view name, Vector4i value)
{
	variables[name] = value;
}

void RenderGraph::setImageOutputCallback(std::string_view name, std::function<void(Image&)> callback)
{
	if (callback) {
		auto& c = imageOutputCallbacks[name];
		c.calllback = std::move(callback);
	} else {
		imageOutputCallbacks.erase(name);
	}
}

Image* RenderGraph::getImageOutputForNode(const String& nodeId, Vector2i imageSize) const
{
	const auto iter = imageOutputCallbacks.find(nodeId);
	if (iter == imageOutputCallbacks.end()) {
		return nullptr;
	}
	auto& img = iter->second.image;
	if (!img || img->getSize() != imageSize) {
		img = std::make_unique<Image>(Image::Format::RGBA, imageSize);
	}
	return img.get();
}

void RenderGraph::notifyImage(const String& nodeId) const
{
	const auto iter = imageOutputCallbacks.find(nodeId);
	if (iter != imageOutputCallbacks.end()) {
		return iter->second.calllback(*iter->second.image);
	}
}

std::shared_ptr<Texture> RenderGraph::getOutputTexture(const String& id)
{
	auto lock = UniqueLock(mutex);
	requestedThisFrame.insert(id);
	if (const auto iter = outputTextures.find(id); iter != outputTextures.end()) {
		return iter->second;
	}
	return {};
}

std::shared_ptr<Texture> RenderGraph::getOutputTextureRenderThread(const String& id)
{
	auto* targetNode = tryGetNode(id);
	if (!targetNode) {
		return nullptr;
	}

	if (targetNode->enabledOnDemand) {
		targetNode->enabled = true;
		targetNode->framesSinceDemanded = 0;
	}

	const auto& pin = targetNode->getInputPins().at(0);
	return pin.texture;
}

void RenderGraph::setRenderSize(const String& id, const Vector2i& size)
{
	auto* targetNode = tryGetNode(id);
	if (!targetNode) {
		Logger::logWarning("Can't set size for unknown render graph node: \"" + id + "\"", true);
		return;
	}

	if (targetNode->currentSize != size) {
		targetNode->currentSize = size;
		targetNode->renderTarget.reset();
	}

	userNodeSizes[id] = size;
}

void RenderGraph::setRenderEnabled(const String& id, bool enabled)
{
	auto* targetNode = tryGetNode(id);
	if (!targetNode) {
		Logger::logWarning("Can't set enabled status for unknown render graph node: \"" + id + "\"", true);
		return;
	}

	targetNode->enabled = enabled;
}

void RenderGraph::setBypass(const String& id, bool bypass)
{
	auto* targetNode = tryGetNode(id);
	if (!targetNode) {
		Logger::logWarning("Can't set bypass status for unknown render graph node: \"" + id + "\"", true);
		return;
	}

	targetNode->bypass = bypass;
}

void RenderGraph::setIgnoreDependencies(const String& id, bool ignore)
{
	auto* targetNode = tryGetNode(id);
	if (!targetNode) {
		Logger::logWarning("Can't set ignore dependencies status for unknown render graph node: \"" + id + "\"", true);
		return;
	}

	targetNode->ignoreDependencies = ignore;
}

void RenderGraph::clearImageOutputCallbacks()
{
	imageOutputCallbacks.clear();
}

bool RenderGraph::remapNode(uint8_t toNodeInputPin, std::string_view fromNodeName, uint8_t toNodeOutputPin)
{
	auto* fromNode = tryGetNode(fromNodeName);
	auto* toNode = tryGetNode(remapOutputNode);
	if (!toNode || !fromNode) {
		return false;
	}
	
	toNode->disconnectInput(toNodeInputPin);
	toNode->connectInput(toNodeInputPin, *fromNode, toNodeOutputPin);
	return true;
}

void RenderGraph::resetRemapNode()
{
	auto* toNode = tryGetNode(remapOutputNode);
	if (!toNode) {
		return;
	}

	for (auto& mapping: defaultOutputMapping) {
		toNode->disconnectInput(mapping.first);

		for (const auto& [otherId, otherPin]: mapping.second) {
			if (auto* other = tryGetNode(otherId)) {
				toNode->connectInput(mapping.first, *other, otherPin);
				//Logger::logInfo("Connecting " + remapOutputNode + ":" + toString(static_cast<int>(mapping.first)) + " to " + otherId + ":" + static_cast<int>(otherPin));
			}
		}
	}
}

void RenderGraph::setRemapOutputNode(std::string_view toNodeName)
{
	auto* toNode = tryGetNode(toNodeName);
	if (!toNode) {
		remapOutputNode = "";
		return;
	}

	defaultOutputMapping.clear();
	for (size_t i = 0; i < toNode->getInputPins().size(); ++i) {
		auto& pin = toNode->getInputPins()[i];
		Vector<std::pair<String, uint8_t>> connections;
		for (auto& p: pin.others) {
			connections.emplace_back(p.node->id, p.otherId);
		}
		defaultOutputMapping.emplace_back(static_cast<uint8_t>(i), std::move(connections));
	}
	remapOutputNode = toNodeName;
}

void RenderGraph::resetGraph()
{
	loadDefinition(graphDefinition);
}

ResourceMemoryUsage RenderGraph::getMemoryUsage() const
{
	ResourceMemoryUsage result = { sizeof(*this), 0 };
	for (const auto& n: nodes) {
		result += n->getMemoryUsage();
	}
	return result;
}

void RenderGraph::unloadTextures()
{
	for (auto& n: nodes) {
		n->resetTextures();
	}
}

void RenderGraph::Variable::apply(Material& material, const String& name) const
{
	switch (type) {
	case VariableType::Float:
		material.set(name, var.x);
		break;
	case VariableType::Float2:
		material.set(name, var.xy());
		break;
	case VariableType::Float3:
		material.set(name, var.xyz());
		break;
	case VariableType::Float4:
		material.set(name, var);
		break;
	case VariableType::Int:
		material.set(name, intVar.x);
		break;
	case VariableType::Int2:
		material.set(name, intVar.xy());
		break;
	case VariableType::Int3:
		material.set(name, intVar.xyz());
		break;
	case VariableType::Int4:
		material.set(name, intVar);
		break;
	default:
		break;
	}
}

RenderGraph::Variable& RenderGraph::Variable::operator=(float v)
{
	var = Vector4f(v, 0, 0, 0);
	type = VariableType::Float;
	return *this;
}

RenderGraph::Variable& RenderGraph::Variable::operator=(Vector2f v)
{
	var = Vector4f(v.x, v.y, 0, 0);
	type = VariableType::Float2;
	return *this;
}

RenderGraph::Variable& RenderGraph::Variable::operator=(Vector3f v)
{
	var = Vector4f(v.x, v.y, v.z, 0);
	type = VariableType::Float3;
	return *this;
}

RenderGraph::Variable& RenderGraph::Variable::operator=(Vector4f v)
{
	var = v;
	type = VariableType::Float4;
	return *this;
}

RenderGraph::Variable& RenderGraph::Variable::operator=(Colour4f v)
{
	var = Vector4f(v.r, v.g, v.b, v.a);
	type = VariableType::Float4;
	return *this;
}

RenderGraph::Variable& RenderGraph::Variable::operator=(int v)
{
	intVar = Vector4i(v, 0, 0, 0);
	type = VariableType::Int;
	return *this;
}

RenderGraph::Variable& RenderGraph::Variable::operator=(Vector2i v)
{
	intVar = Vector4i(v, 0, 0);
	type = VariableType::Int2;
	return *this;
}

RenderGraph::Variable& RenderGraph::Variable::operator=(Vector3i v)
{
	intVar = Vector4i(v, 0);
	type = VariableType::Int3;
	return *this;
}

RenderGraph::Variable& RenderGraph::Variable::operator=(Vector4i v)
{
	intVar = v;
	type = VariableType::Int4;
	return *this;
}

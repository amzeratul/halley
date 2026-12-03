#pragma once
#include <memory>

#include "halley/data_structures/vector.h"

#include "render_graph_pin_type.h"
#include "halley/graphics/texture_descriptor.h"
#include "halley/graphics/sprite/sprite.h"
#include "halley/concurrency/mutex.h"
#include "halley/data_structures/hash_map.h"

namespace Halley {
	class RenderGraphDefinition;
	class Camera;
	class TextureRenderTarget;
	class Texture;
	class RenderTarget;
	class VideoAPI;
	class RenderGraph;
	class RenderContext;
	class Painter;
	class Material;
	class RenderGraphNode;

	class RenderGraph {
	public:
		using PaintMethod = std::function<void(Painter&)>;
		using CheckPaintMethod = std::function<bool()>;
		using DrawCallback = std::function<void(SpriteMaskBase, Painter&)>;
		using CheckDrawCallback = std::function<bool(gsl::span<const SpriteMaskBase>)>;

		RenderGraph();
		explicit RenderGraph(std::shared_ptr<const RenderGraphDefinition> graphDefinition);

		void update();
		void render(const RenderContext& rc, VideoAPI& video, std::optional<Vector2i> renderSize = {});

		void clearCameras();
		const Camera* tryGetCamera(std::string_view id) const;
		void setCamera(std::string_view id, const Camera& camera);

		void setDrawCallback(DrawCallback callback);
		void setCheckDrawCallback(CheckDrawCallback callback);
		void draw(SpriteMaskBase mask, Painter& painter) const;
		bool checkDraw(gsl::span<const SpriteMaskBase> masks, std::string_view preDraw, std::string_view postDraw) const;
		bool checkDraw(std::string_view method) const;

		const PaintMethod* tryGetPaintMethod(std::string_view id) const;
		void setPaintMethod(std::string_view id, PaintMethod method, CheckPaintMethod checkPaintMethod = {});

		void applyVariable(Material& material, const String& name, const ConfigNode& value) const;
		void setVariable(std::string_view name, float value);
		void setVariable(std::string_view name, Vector2f value);
		void setVariable(std::string_view name, Vector3f value);
		void setVariable(std::string_view name, Vector4f value);
		void setVariable(std::string_view name, Colour4f value);
		void setVariable(std::string_view name, int value);
		void setVariable(std::string_view name, Vector2i value);
		void setVariable(std::string_view name, Vector3i value);
		void setVariable(std::string_view name, Vector4i value);

		void setImageOutputCallback(std::string_view name, std::function<void(Image&)> callback);
		void clearImageOutputCallbacks();
		Image* getImageOutputForNode(const String& nodeId, Vector2i imageSize) const;
		void notifyImage(const String& nodeId) const;

		std::shared_ptr<Texture> getOutputTexture(const String& id);
		std::shared_ptr<Texture> getOutputTextureRenderThread(const String& id);
		void setRenderSize(const String& id, const Vector2i& size);
		void setRenderEnabled(const String& id, bool enabled);
		void setBypass(const String& id, bool bypass);
		void setIgnoreDependencies(const String& id, bool ignore);

		void setRemapOutputNode(std::string_view toNodeName);
		bool remapNode(uint8_t toNodeInputPin, std::string_view fromNodeName, uint8_t toNodeOutputPin);
		void resetRemapNode();

		void resetGraph();

		ResourceMemoryUsage getMemoryUsage() const;
		void unloadTextures();

	private:
		enum class VariableType {
			None,
			Float,
			Float2,
			Float3,
			Float4,
			Int,
			Int2,
			Int3,
			Int4
		};
		
		struct Variable {
			Vector4f var;
			Vector4i intVar;
			VariableType type = VariableType::None;

			void apply(Material& material, const String& name) const;
			Variable& operator=(float v);
			Variable& operator=(Vector2f v);
			Variable& operator=(Vector3f v);
			Variable& operator=(Vector4f v);
			Variable& operator=(Colour4f v);
			Variable& operator=(int v);
			Variable& operator=(Vector2i v);
			Variable& operator=(Vector3i v);
			Variable& operator=(Vector4i v);
		};

		struct ImageOutputCallback {
			mutable std::unique_ptr<Image> image;
			std::function<void(Image&)> calllback;
		};
		
		Vector<std::unique_ptr<RenderGraphNode>> nodes;
		std::map<GraphNodeId, RenderGraphNode*> nodeMap;
		
		std::map<String, Camera> cameras;
		std::map<String, PaintMethod> paintMethods;
		std::map<String, CheckPaintMethod> checkPaintMethods;
		std::map<String, Variable> variables;
		std::map<String, ImageOutputCallback> imageOutputCallbacks;
		DrawCallback drawCallback;
		CheckDrawCallback checkDrawCallback;

		String remapOutputNode;
		Vector<std::pair<uint8_t, Vector<std::pair<String, uint8_t>>>> defaultOutputMapping;
		std::optional<Vector2i> lastRenderSize;

		std::shared_ptr<const RenderGraphDefinition> graphDefinition;
		int lastDefinitionVersion = 0;

		HashMap<String, Vector2i> userNodeSizes;
		
		Mutex mutex;
		HashMap<String, std::shared_ptr<Texture>> outputTextures;
		HashSet<String> requestedThisFrame;

		void addNode(GraphNodeId id, std::unique_ptr<RenderGraphNode> node);
		RenderGraphNode* getNode(GraphNodeId id);
		RenderGraphNode* tryGetNode(const String& id);

		void loadDefinition(std::shared_ptr<const RenderGraphDefinition> definition);

		void processUpdateRequests();
		void pushRenderResults();
	};


	class RenderGraphCommand
	{
	public:
		virtual void apply(RenderGraph& renderGraph) const = 0;
		virtual ~RenderGraphCommand() = default;
	};

	class RenderGraphChangeSizeCommand : public RenderGraphCommand
	{
	public:
		RenderGraphChangeSizeCommand(String id, Vector2i newSize)
			: id(std::move(id))
			, newSize(newSize)
		{  }

		void apply(RenderGraph& renderGraph) const override
		{
			renderGraph.setRenderSize(id, newSize);
		}

	private:
		const String id{};
		const Vector2i newSize{};
	};
}

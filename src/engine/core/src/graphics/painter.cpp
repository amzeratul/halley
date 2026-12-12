#include "halley/graphics/painter.h"

#include "halley/support/assert.h"

#include "halley/graphics/render_context.h"
#include "halley/graphics/render_target/render_target.h"
#include "halley/graphics/material/material.h"
#include "halley/graphics/material/material_definition.h"
#include "halley/graphics/material/material_parameter.h"
#include <cstring> // memmove
#include "halley/support/assert.h"


#include "halley/api/video_api.h"
#include "halley/graphics/render_snapshot.h"
#include "halley/maths/bezier.h"
#include "halley/maths/polygon.h"
#include "halley/support/logger.h"
#include "halley/support/profiler.h"
#include "halley/utils/algorithm.h"
#include "halley/resources/resources.h"

using namespace Halley;

struct LineVertex {
	Vector4f colour;
	Vector4f dashing;
	Vector2f position;
	Vector2f normal;
	Vector2f width;
	char _padding[8];
};

Painter::Painter(VideoAPI& video, Resources& resources)
	: halleyGlobalMaterial(resources.get<MaterialDefinition>("Halley/MaterialBase")->createMaterialUnique(true))
	, resources(resources)
	, video(video)
	, solidLineMaterial(resources.get<MaterialDefinition>("Halley/SolidLine")->createMaterial())
	, solidPolygonMaterial(resources.get<MaterialDefinition>("Halley/SolidPolygon")->createMaterial())
	, blitMaterial(resources.get<MaterialDefinition>("Halley/Blit")->createMaterial())
	, blitDepthMaterial(resources.get<MaterialDefinition>("Halley/BlitDepth")->createMaterial())
{
}

Painter::~Painter()
{
}

void Painter::startRender()
{
	Material::resetBindCache();
	prevDrawCalls = nDrawCalls;
	prevTriangles = nTriangles;
	prevVertices = nVertices;
	nDrawCalls = nTriangles = nVertices = 0;
	frameStart = frameEnd = 0;

	refreshBufferCaches();
	resetPending();
	doStartRender();
}

void Painter::endRender()
{
	flush();
	
	ProfilerEvent event(ProfilerEventType::PainterEndRender, "", reinterpret_cast<uint64_t>(this));
	doEndRender();

	stopRecording();

	camera = Camera();
	viewPort = Rect4i(0, 0, 0, 0);
}

void Painter::flush()
{
	flushPending();
}

void Painter::resetState()
{
	curClip = Rect4i(0, 0, 1, 1);
	setClip();
	updateClip();
}

Rect4f Painter::getWorldViewAABB() const
{
	Vector2f size = Vector2f(viewPort.getSize()) / camera.getZoom();
	HalleyAssertDev(camera.getZAngle().getRadians() == 0); // Camera rotation not accounted by following line
	auto camPos = camera.getPosition();
	return Rect4f(Vector2f(camPos.x, camPos.y) - size * 0.5f, size.x, size.y);
}

void Painter::clear(std::optional<Colour> colour, std::optional<float> depth, std::optional<uint8_t> stencil)
{
	if (recordingSnapshot) {
		const auto commandIdx = recordingSnapshot->getNumCommands();
		recordingSnapshot->clear(colour, depth, stencil, curDebugGroupStack.empty() ? String::emptyString() : curDebugGroupStack.back());
		recordTimestamp(TimestampType::CommandStart, commandIdx);
		doClear(colour, depth, stencil);
		recordTimestamp(TimestampType::CommandEnd, commandIdx);
	} else {
		doClear(colour, depth, stencil);
	}
}

static Vector4f& getVertPos(char* vertexAttrib, size_t vertPosOffset)
{
	return *reinterpret_cast<Vector4f*>(vertexAttrib + vertPosOffset);
}

Painter::PainterVertexData Painter::addDrawData(const std::shared_ptr<const Material>& material, size_t numVertices, size_t numIndices, bool standardQuadsOnly)
{
	updateClip();

	constexpr auto maxVertices = size_t(std::numeric_limits<IndexType>::max()) + 1;
	if (numVertices > maxVertices) {
		throw Exception("Too many vertices in draw call: " + toString(numVertices) + ", maximum is " + toString(maxVertices), HalleyExceptions::Graphics);
	}
	if (verticesPending + numVertices > maxVertices) {
		flushPending();
	}

	HalleyAssertDev(material != nullptr);
	HalleyAssertDev(numVertices > 0);
	HalleyAssertDev(numIndices >= numVertices);

	startDrawCall(material);

	PainterVertexData result;

	result.vertexSize = material->getDefinition().getVertexSize();
	result.vertexStride = material->getDefinition().getVertexStride();
	result.dataSize = numVertices * result.vertexStride;
	makeSpaceForPendingVertices(result.dataSize);
	makeSpaceForPendingIndices(numIndices);

	result.dstVertex = vertexBuffer.data() + bytesPending;
	result.dstIndex = indexBuffer.data() + indicesPending;
	result.firstIndex = static_cast<IndexType>(verticesPending);

	indicesPending += numIndices;
	verticesPending += numVertices;
	bytesPending += result.dataSize;
	allIndicesAreQuads &= standardQuadsOnly;

	pendingDebugGroupStack = curDebugGroupStack;

	return result;
}

void Painter::draw(const std::shared_ptr<const Material>& material, size_t numVertices, const void* vertexData, gsl::span<const IndexType> indices, PrimitiveType primitiveType)
{
	HalleyAssertDev(primitiveType == PrimitiveType::Triangle);
	HalleyAssertDev(indices.size() % 3 == 0);

	const auto result = addDrawData(material, numVertices, indices.size(), false);

	memcpy(result.dstVertex, vertexData, result.dataSize);

	for (size_t i = 0; i < size_t(indices.size()); ++i) {
		result.dstIndex[i] = indices[i] + result.firstIndex;
	}
}

void Painter::drawQuads(const std::shared_ptr<const Material>& material, size_t numVertices, const void* vertexData)
{
	HalleyAssertDev(numVertices % 4 == 0);
	HalleyAssertDev(vertexData != nullptr);

	const auto result = addDrawData(material, numVertices, numVertices * 3 / 2, true);

	memcpy(result.dstVertex, vertexData, result.dataSize);
	generateQuadIndices(result.firstIndex, numVertices / 4, result.dstIndex);
}

void Painter::drawQuadSprites(const std::shared_ptr<const Material>& material, size_t totalNumSprites, const void* vertexData)
{
	HalleyAssertDev(vertexData != nullptr);

	constexpr size_t verticesPerSprite = 4;
	constexpr size_t maxSpritesPerCall = (static_cast<size_t>(std::numeric_limits<IndexType>::max()) + 1) / verticesPerSprite;
	size_t numSpritesLeft = totalNumSprites;
	size_t offset = 0;

	while (numSpritesLeft > 0) {
		const size_t numSprites = std::min(numSpritesLeft, maxSpritesPerCall);
		const size_t numVertices = verticesPerSprite * numSprites;
		const size_t vertPosOffset = material->getDefinition().getVertexPosOffset();

		const auto result = addDrawData(material, numVertices, numSprites * 6, true);

		const char* const src = static_cast<const char*>(vertexData) + offset;

		for (size_t i = 0; i < numSprites; i++) {
			for (size_t j = 0; j < verticesPerSprite; j++) {
				const size_t srcOffset = i * result.vertexStride;
				const size_t dstOffset = (i * verticesPerSprite + j) * result.vertexStride;
				memcpy(result.dstVertex + dstOffset, src + srcOffset, result.vertexSize);

				constexpr static Vector2f vertPosList[] = { Vector2f(0, 0), Vector2f(1, 0), Vector2f(1, 1), Vector2f(0, 1)};
				const auto vertPos = Vector4f(vertPosList[j], vertPosList[j]);
				memcpy(result.dstVertex + dstOffset + vertPosOffset, &vertPos, sizeof(vertPos));
			}
		}

		generateQuadIndices(result.firstIndex, numSprites, result.dstIndex);

		numSpritesLeft -= numSprites;
		offset += numSprites * material->getDefinition().getVertexStride();
	}
}

void Painter::drawSprites(const std::shared_ptr<const Material>& material, size_t totalNumSprites, const void* vertexData, gsl::span<const gsl::span<const Vector2f>> vertexPositions)
{
	HalleyAssertDev(vertexData != nullptr);

	const size_t vertPosOffset = material->getDefinition().getVertexPosOffset();
	constexpr auto vertPosList = std::to_array({ Vector2f(0, 0), Vector2f(1, 0), Vector2f(1, 1), Vector2f(0, 1)});
	gsl::span<const Vector2f> defaultVertexList = vertPosList;

	constexpr size_t maxVerticesPerCall = std::numeric_limits<IndexType>::max();
	size_t numSpritesLeft = totalNumSprites;
	size_t firstSprite = 0;

	while (numSpritesLeft > 0) {
		size_t numSprites = 0;
		size_t numVertices = 0;
		size_t numIndices = 0;
		for (size_t i = 0; i < numSpritesLeft; ++i) {
			const auto& vs = vertexPositions[i + firstSprite];
			const auto n = vs.size() < 3 ? vertPosList.size() : vs.size();
			if (numVertices + n > maxVerticesPerCall) [[unlikely]] {
				break;
			} else {
				numSprites++;
				numVertices += n;
				numIndices += 3 * (n - 2);
			}
		}

		HalleyAssertDev(numSprites > 0);

		const auto result = addDrawData(material, numVertices, numIndices, false);
		IndexType nextIdx = result.firstIndex;
		IndexType* dstIndex = result.dstIndex;
		char* dstVertex = result.dstVertex;

		const char* const src = static_cast<const char*>(vertexData) + firstSprite * material->getDefinition().getVertexStride();

		for (size_t i = 0; i < numSprites; i++) {
			const auto& vs = vertexPositions[i + firstSprite];
			const auto& curVertexPositions = vs.size() < 3 ? defaultVertexList : vs;
			const auto curNVertices = curVertexPositions.size();
			
			for (size_t j = 0; j < curNVertices; j++) {
				const size_t srcOffset = i * result.vertexStride;
				const size_t dstOffset = j * result.vertexStride;
				memcpy(dstVertex + dstOffset, src + srcOffset, result.vertexSize);

				const auto vertPos = Vector4f(curVertexPositions[j], curVertexPositions[j]);
				memcpy(dstVertex + dstOffset + vertPosOffset, &vertPos, sizeof(vertPos));
			}

			// Assumes convex polygon
			const auto nWritten = generateFanIndices(nextIdx, curNVertices - 2, dstIndex);
			nextIdx += static_cast<IndexType>(curNVertices);
			dstIndex += nWritten;
			dstVertex += curNVertices * result.vertexStride;
		}

		numSpritesLeft -= numSprites;
		firstSprite += numSprites;
	}
}

void Painter::drawSlicedSprite(const std::shared_ptr<const Material>& material, Vector2f scale, Vector4f slices, const void* vertexData)
{
	HalleyAssertDev(vertexData != nullptr);
	if (scale.x < 0.00001f || scale.y < 0.00001f) {
		//throw Exception("Scale is zero for material with texture " + material->getTexture(0)->getAssetId());
		return;
	}
	//HalleyAssertDev(scale.x > 0.0001f);
	//HalleyAssertDev(scale.y > 0.0001f);

	//         a        c
	//   00 -- 01 ----- 02 -- 03
	//   |     |        |     |
	// b 04 -- 05 ----- 06 -- 07
	//   |     |        |     |
	//   |     |        |     |
	// d 08 -- 09 ----- 10 -- 11
	//   |     |        |     |
	//   12 -- 13 ----- 14 -- 15

	const size_t numVertices = 16;
	const size_t numIndices = 9 * 6; // 9 quads, 6 indices per quad
	const size_t vertPosOffset = material->getDefinition().getVertexPosOffset();

	const auto result = addDrawData(material, numVertices, numIndices, false);
	const char* const src = static_cast<const char*>(vertexData);

	// Vertices
	std::array<Vector2f, 4> pos = {{ Vector2f(0, 0), Vector2f(slices.x / scale.x, slices.y / scale.y), Vector2f(1 - slices.z / scale.x, 1 - slices.w / scale.y), Vector2f(1, 1) }};
	std::array<Vector2f, 4> tex = {{ Vector2f(0, 0), Vector2f(slices.x, slices.y), Vector2f(1 - slices.z, 1 - slices.w), Vector2f(1, 1) }};
	for (size_t i = 0; i < numVertices; i++) {
		const size_t ix = i & 3;
		const size_t iy = i >> 2;
		const size_t dstOffset = i * result.vertexStride;

		memcpy(result.dstVertex + dstOffset, src, result.vertexSize);

		Vector4f& vertPos = getVertPos(result.dstVertex + dstOffset, vertPosOffset);
		vertPos = Vector4f(pos[ix].x, pos[iy].y, tex[ix].x, tex[iy].y);
	}

	// Indices
	IndexType* dstIndex = result.dstIndex;
	for (size_t y = 0; y < 3; y++) {
		for (size_t x = 0; x < 3; x++) {
			generateQuadIndicesOffset(static_cast<IndexType>(result.firstIndex + x + (y * 4)), 4, dstIndex);
			dstIndex += 6;
		}
	}
}

void Painter::drawLine(gsl::span<const Vector2f> points, float width, Colour4f colour, bool loop, std::shared_ptr<const Material> material, LineParameters params)
{
	drawLine(points, gsl::span(&width, 1), gsl::span(&colour, 1), loop, std::move(material), std::move(params));
}

void Painter::drawLine(gsl::span<const Vector2f> points, gsl::span<const float> widths, gsl::span<const Colour4f> colours, bool loop, std::shared_ptr<const Material> material, LineParameters params)
{
	if (!material) {
		material = getSolidLineMaterial();
	}

	// Need at least two points to draw a line
	if (points.size() < 2 || widths.empty() || colours.empty()) {
		return;
	}

	constexpr float normalPos[] = { -1, 1, 1, -1 };
	constexpr size_t pointIdxOffset[] = { 0, 0, 1, 1 };

	const size_t nPoints = points.size();
	const size_t nSegments = (loop ? nPoints : (nPoints - 1));
	Vector<LineVertex> vertices(nSegments * 4);

	auto segmentNormal = [&] (size_t i) -> std::optional<Vector2f>
	{
		if (!loop && i >= nSegments) {
			return {};
		} else {
			return (points[(i + 1) % nPoints] - points[i % nPoints]).normalized().orthoLeft();
		}
	};

	auto makeNormal = [] (Vector2f a, std::optional<Vector2f> maybeB) -> Vector2f
	{
		// Enabling this makes it looks nicer, but also introduces a lot of edge cases with acute angles that are very hard to deal with, so only enable for angles >= 90 degrees
		if (maybeB && maybeB.value().dot(a) >= -0.001f) {
			const auto b = maybeB.value();
			const auto c = (a + b).normalized();
			const auto cosHalfAlpha = c.dot(a);
			return c * (1.0f / cosHalfAlpha);
		} else {
			return a;
		}
	};

	std::optional<Vector2f> prevNormal = loop ? segmentNormal(nSegments - 1) : std::optional<Vector2f>();
	Vector2f normal = segmentNormal(0).value();

	const float zoom = getCurrentCamera().getZoom();
	const float pixelAlignOffset = params.pixelAlign ? std::fmod(widths[0] * zoom, 2.0f) / (2.0f * zoom) : 0.0f;

	float curLen = 0;
	for (size_t i = 0; i < nSegments; ++i) {
		std::optional<Vector2f> nextNormal = segmentNormal(i + 1);

		const Vector2f v0n = makeNormal(normal, prevNormal);
		const Vector2f v1n = makeNormal(normal, nextNormal);

		const float segmentLength = (points[(i + 1) % nPoints] - points[i]).length();
		const float nextCurLen = curLen + segmentLength;
		std::array<float, 2> curLens = { curLen, nextCurLen };
		curLen = nextCurLen;

		for (size_t j = 0; j < 4; ++j) {
			const size_t idx = i * 4 + j;
			const auto pointIdx = (i + pointIdxOffset[j]) % nPoints;
			auto& v = vertices[idx];
			v.colour = colours[std::min(pointIdx, colours.size() - 1)].toVector4();
			v.position = points[pointIdx] + Vector2f(pixelAlignOffset, pixelAlignOffset);
			v.normal = j <= 1 ? v0n : v1n;
			v.width.x = widths[std::min(pointIdx, colours.size() - 1)];
			v.width.y = normalPos[j];
			v.dashing = Vector4f(curLens[pointIdxOffset[j]], params.onLength, params.offLength, 0);
		}

		prevNormal = normal;
		if (nextNormal) {
			normal = nextNormal.value();
		}
	}

	drawQuads(material, vertices.size(), vertices.data());
}

void Painter::drawLine(const LineSegment& line, float width, Colour4f colour, bool loop, std::shared_ptr<const Material> material, LineParameters params)
{
	drawLine(gsl::span<const Vector2f>(&line.a, 2), width, colour, loop, std::move(material), params);
}

void Painter::drawLine(const BezierQuadratic& bezier, float width, Colour4f colour, std::shared_ptr<const Material> material, LineParameters params)
{
	auto points = bezier.toLineSegments();
	drawLine(points, width, colour, false, material, params);
}

void Painter::drawLine(const BezierCubic& bezier, float width, Colour4f colour, std::shared_ptr<const Material> material, LineParameters params)
{
	auto points = bezier.toLineSegments();
	drawLine(points, width, colour, false, material, params);
}

void Painter::drawArrow(Vector2f from, Vector2f to, float headSize, float width, Colour4f colour, Vector2f anisotropy, std::shared_ptr<const Material> material)
{
	const auto fwd = (to - from).normalized();
	const auto right = (fwd * anisotropy).orthoRight() / anisotropy;

	const auto p0 = to;
	const auto p3 = from;
	const auto p1 = p0 - (headSize * fwd) + (headSize * 0.5f * right);
	const auto p2 = p0 - (headSize * fwd) - (headSize * 0.5f * right);

	drawLine(Vector<Vector2f>{{ p3, p0 }}, width, colour, false, material);
	drawLine(Vector<Vector2f>{{ p1, to }}, width, colour, false, material);
	drawLine(Vector<Vector2f>{{ p2, to }}, width, colour, false, material);
}

static size_t getSegmentsForArc(float radius, float arcLen)
{
	return clamp(size_t(arcLen / float(pi() * 2) * 50.0f), size_t(4), size_t(256));
}

void Painter::drawCircle(Vector2f centre, float radius, float width, Colour4f colour, std::shared_ptr<const Material> material, LineParameters params, std::optional<Colour4f> fillColour)
{
	const size_t n = getSegmentsForArc(radius, 2 * float(pi()));
	Vector<Vector2f> points;
	for (size_t i = 0; i < n; ++i) {
		points.push_back(centre + Vector2f(radius, 0).rotate(Angle1f::fromRadians(i * 2.0f * float(pi()) / n)));
	}

	if (fillColour) {
		drawPolygon(Polygon(points), *fillColour);
	}

	drawLine(points, width, colour, true, std::move(material), params);
}

void Painter::drawCircle(Circle circle, float width, Colour4f colour, std::shared_ptr<const Material> material, LineParameters params, std::optional<Colour4f> fillColour)
{
	drawCircle(circle.getCentre(), circle.getRadius(), width, colour, std::move(material), params, fillColour);
}

void Painter::drawCircleArc(Vector2f centre, float radius, float width, Angle1f from, Angle1f to, Colour4f colour, std::shared_ptr<const Material> material, LineParameters params)
{
	const float arcLen = (to - from).getRadians() + (from.turnSide(to) > 0 ? 0.0f : 0 * float(pi()));
	const size_t n = getSegmentsForArc(radius, arcLen);
	Vector<Vector2f> points;
	for (size_t i = 0; i < n; ++i) {
		points.push_back(centre + Vector2f(radius, 0).rotate(from + Angle1f::fromRadians(i * arcLen / (n - 1))));
	}
	drawLine(points, width, colour, false, std::move(material), params);
}

void Painter::drawCircleArc(Circle circle, float width, Angle1f from, Angle1f to, Colour4f colour, std::shared_ptr<const Material> material, LineParameters params)
{
	drawCircleArc(circle.getCentre(), circle.getRadius(), width, from, to, colour, std::move(material), params);
}

void Painter::drawEllipse(Vector2f centre, Vector2f radius, float width, Colour4f colour, std::shared_ptr<const Material> material, LineParameters params, std::optional<Colour4f> fillColour)
{
	const size_t n = getSegmentsForArc(std::max(radius.x, radius.y), 2 * float(pi()));
	Vector<Vector2f> points;
	for (size_t i = 0; i < n; ++i) {
		points.push_back(centre + Vector2f(1.0f, 0).rotate(Angle1f::fromRadians(i * 2.0f * float(pi()) / n)) * radius);
	}

	if (fillColour) {
		drawPolygon(Polygon(points), *fillColour);
	}

	drawLine(points, width, colour, true, std::move(material), params);
}

void Painter::drawRect(Rect4f rect, float width, Colour4f colour, std::shared_ptr<const Material> material, LineParameters params)
{
	Vector<Vector2f> points;
	points.push_back(rect.getTopLeft());
	points.push_back(rect.getTopRight());
	points.push_back(rect.getBottomRight());
	points.push_back(rect.getBottomLeft());
	drawLine(points, width, colour, true, std::move(material), params);
}

void Painter::drawPolygon(const Polygon& polygon, Colour4f colour, std::shared_ptr<const Material> material)
{
	if (!polygon.isValid()) {
		return;
	}
	
	if (!material) {
		material = getSolidPolygonMaterial();
	}
	
	if (!polygon.isConvex()) {
		for (const auto& p: polygon.splitIntoConvex()) {
			drawPolygon(p, colour, material);
		}
		return;
	}

	auto col = Vector4f(colour.r, colour.g, colour.b, colour.a);
	
	const auto& vs = polygon.getVertices();
	const auto n = vs.size();
	Vector<LineVertex> vertices(n);
	for (size_t i = 0; i < n; ++i) {
		vertices[i].position = vs[i];
		vertices[i].colour = col;
		vertices[i].normal = Vector2f();
		vertices[i].width = Vector2f();
	}
	Vector<IndexType> indices((n - 2) * 3);
	for (size_t i = 0; i < n - 2; ++i) {
		indices.push_back(0);
		indices.push_back(static_cast<IndexType>(i) + 1);
		indices.push_back(static_cast<IndexType>(i) + 2);
	}

	draw(material, vertices.size(), vertices.data(), indices, PrimitiveType::Triangle);
}

void Painter::blitTexture(const std::shared_ptr<const Texture>& texture, TargetBufferType blitType)
{
	struct BlitVertex {
		Vector4f p;
		Vector4f t;
	};
	std::array<BlitVertex, 4> vs;
	vs[0] = BlitVertex{ Vector4f(-1, -1, 0, 1), Vector4f(0, 1, 0, 0) };
	vs[1] = BlitVertex{ Vector4f(1, -1, 0, 1),  Vector4f(1, 1, 0, 0) };
	vs[2] = BlitVertex{ Vector4f(1, 1, 0, 1),   Vector4f(1, 0, 0, 0) };
	vs[3] = BlitVertex{ Vector4f(-1, 1, 0, 1),  Vector4f(0, 0, 0, 0) };

	std::array<uint16_t, 6> indices = { 0, 1, 3, 1, 2, 3 };

	const auto material = blitType == TargetBufferType::Depth ? blitDepthMaterial : blitMaterial;
	material->set(0, texture);
	draw(material, 4, vs.data(), indices, PrimitiveType::Triangle);
	flushPending();
	material->set(0, std::shared_ptr<const Texture>{});
}

void Painter::setLogging(bool logging)
{
	this->logging = logging;
}

void Painter::pushDebugGroup(const String& id)
{
	flush();
	curDebugGroupStack.push_back(id);
}

void Painter::popDebugGroup()
{
	flush();
	curDebugGroupStack.pop_back();
}

void Painter::startRecording(RenderSnapshot* snapshot)
{
	flush();
	stopRecording();
	recordingSnapshot = snapshot;
	if (recordingSnapshot) {
		recordingSnapshot->start();
	}

	recordingPerformance = startPerformanceMeasurement();
	if (recordingPerformance) {
		recordTimestamp(TimestampType::FrameStart, 0);
		frameStartCPUTime = std::chrono::steady_clock::now();
	}
}

void Painter::stopRecording()
{
	if (recordingPerformance) {
		flush();

		recordTimestamp(TimestampType::FrameEnd, 0);
		endPerformanceMeasurement();

		if (recordingSnapshot) {
			recordingSnapshot->end();
			recordingSnapshot = nullptr;
		}
		recordingPerformance = false;
	}
}

void Painter::bindStructuredBuffer(size_t index, const MaterialStructuredBufferDefinition& bufDef, MaterialStructuredBuffer& buffer, int pass)
{
	throw Exception("Unimplemented: Painter::BindStructuredBuffer()", HalleyExceptions::Graphics);
}

bool Painter::startPerformanceMeasurement()
{
	return false;
}

void Painter::endPerformanceMeasurement()
{
}

void Painter::recordTimestamp(TimestampType type, size_t id)
{
	if (recordingPerformance) {
		if (recordingSnapshot) {
			recordingSnapshot->addPendingTimestamp();
		}

		doRecordTimestamp(type, id, recordingSnapshot);
	}
}

void Painter::doRecordTimestamp(TimestampType type, size_t id, ITimestampRecorder* snapshot)
{
}

void Painter::onTimestamp(ITimestampRecorder* snapshot, TimestampType type, size_t idx, uint64_t value)
{
	if (type == TimestampType::FrameStart) {
		frameStart = value;
	} else if (type == TimestampType::FrameEnd) {
		frameEnd = value;

		auto& profiler = ProfilerCapture::get();
		const auto profilerEventId = profiler.recordEventStart(ProfilerEventType::GPU, "", 0, frameStartCPUTime);
#ifdef __PROSPERO__
		// The units of time_point is microseconds on PS5
		auto t = frameStartCPUTime + std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::nanoseconds(frameEnd - frameStart));
#else
		auto t = frameStartCPUTime + std::chrono::nanoseconds(frameEnd - frameStart);
#endif
		profiler.recordEventEnd(profilerEventId, t);
	}

	if (snapshot) {
		snapshot->onTimestamp(type, idx, value);
	}
}

void Painter::makeSpaceForPendingVertices(size_t numBytes)
{
	size_t requiredSize = bytesPending + numBytes;
	if (vertexBuffer.size() < requiredSize) {
		vertexBuffer.resize(requiredSize * 2);
	}
}

void Painter::makeSpaceForPendingIndices(size_t numIndices)
{
	size_t requiredSize = indicesPending + numIndices;
	if (indexBuffer.size() < requiredSize) {
		indexBuffer.resize(requiredSize * 2);
	}
}

void Painter::bind(RenderContext& context)
{
	if (recordingSnapshot) {
		recordingSnapshot->bind(context);
	}

	doBind(context.getCamera(), context.getDefaultRenderTarget());
}

void Painter::unbind(RenderContext& context)
{
	flush();

	if (recordingSnapshot) {
		recordingSnapshot->unbind(context);
	}

	doUnbind();
}

void Painter::setCanDrawNonRectangularSprites(bool enabled)
{
	nonRectangularSprites = enabled;
}

void Painter::doBind(const Camera& cam, RenderTarget& renderTarget)
{
	// Setup camera
	camera = cam;
	
	// Set render target
	activeRenderTarget = &renderTarget;
	if (!activeRenderTarget) {
		throw Exception("No active render target", HalleyExceptions::Core);
	}
	camera.activeRenderTarget = activeRenderTarget;
	activeRenderTarget->onBind(*this);

	// Set viewport
	viewPort = camera.getActiveViewPort();
	setViewPort(getRectangleForActiveRenderTarget(viewPort));
	setClip();

	// Update projection
	updateProjection();
}

void Painter::doUnbind()
{
	if (activeRenderTarget) {
		activeRenderTarget->onUnbind(*this);
		activeRenderTarget = nullptr;
		camera.activeRenderTarget = nullptr;
	}
}

void Painter::setRelativeClip(Rect4f rect)
{
	std::array<Vector2f, 4> ps = {{ rect.getTopLeft(), rect.getTopRight(), rect.getBottomLeft(), rect.getBottomRight() }};
	float x0 = std::numeric_limits<float>::max();
	float x1 = -std::numeric_limits<float>::max();
	float y0 = std::numeric_limits<float>::max();
	float y1 = -std::numeric_limits<float>::max();
	for (auto& p: ps) {
		auto point = camera.worldToScreen(p, Rect4f(viewPort));
		x0 = std::min(x0, point.x);
		x1 = std::max(x1, point.x);
		y0 = std::min(y0, point.y);
		y1 = std::max(y1, point.y);
	}
	setClip(Rect4i(Vector2i(Vector2f(x0, y0).round()), Vector2i(Vector2f(x1, y1).round())));
}

void Painter::setClip(std::optional<Rect4i> rect)
{
	pendingClip = rect;
}

Rect4i Painter::getRectangleForActiveRenderTarget(Rect4i r)
{
	HalleyAssertDev(activeRenderTarget);
	int h = activeRenderTarget->getViewPort().getHeight();
	if (activeRenderTarget->getViewportFlipVertical()) {
		int y = h - r.getBottom();
		return Rect4i(Vector2i(r.getLeft(), y), r.getWidth(), r.getHeight());
	} else {
		return r;
	}
}

std::shared_ptr<const Material> Painter::getSolidLineMaterial()
{
	return solidLineMaterial;
}

std::shared_ptr<const Material> Painter::getSolidPolygonMaterial()
{
	return solidPolygonMaterial;
}

MaterialConstantBuffer& Painter::getConstantBuffer(const MaterialDataBlock& dataBlock)
{
	const uint64_t hash = dataBlock.getHash();
	const auto iter = constantBuffers.find(hash);
	if (iter == constantBuffers.end()) {
		auto buffer = std::shared_ptr<MaterialConstantBuffer>(video.createConstantBuffer());
		buffer->update(dataBlock.getData());
		constantBuffers[hash] = ConstantBufferEntry{ buffer, 0 };
		return *buffer;
	} else {
        iter->second.age = 0;
		return *iter->second.buffer;
	}
}

MaterialStructuredBuffer& Painter::getStructuredBuffer(const MaterialStructuredBufferData& data, const MaterialStructuredBufferDefinition& def)
{
	const uint64_t hash = data.getHash();
	const auto iter = structuredBuffers.find(hash);
	if (iter == structuredBuffers.end()) {
		auto buffer = std::shared_ptr<MaterialStructuredBuffer>(video.createStructuredBuffer());
		buffer->update(data.getData(), def.getStride());
		structuredBuffers[hash] = StructuredBufferEntry{ buffer, 0 };
		return *buffer;
	} else {
        iter->second.age = 0;
		return *iter->second.buffer;
	}
}

MaterialStructuredBuffer& Painter::getStructuredBuffer(const String& semantic)
{
	const auto iter = semanticStructuredBuffers.find(semantic);
	if (iter != semanticStructuredBuffers.end()) {
		return *iter->second;
	}

	auto buf = std::shared_ptr(video.createStructuredBuffer());
	semanticStructuredBuffers[semantic] = buf;
	return *buf;
}

void Painter::refreshBufferCaches()
{
	for (auto& [k, v]: constantBuffers) {
		++v.age;
	}
	for (auto& [k, v]: structuredBuffers) {
		++v.age;
	}
	std_ex::erase_if_value(constantBuffers, [] (const ConstantBufferEntry& e) { return e.age >= 10; });
	std_ex::erase_if_value(structuredBuffers, [] (const StructuredBufferEntry& e) { return e.age >= 10; });
}

void Painter::startDrawCall(const std::shared_ptr<const Material>& material)
{
	material->markInActiveUse();

	constexpr bool enableDynamicBatching = true;

	if (material != materialPending || pendingDebugGroupStack != curDebugGroupStack) {
		if (!enableDynamicBatching || (materialPending != std::shared_ptr<const Material>() && !(*material == *materialPending))) {
			flushPending();
		}
		materialPending = material;
	}
}

void Painter::flushPending()
{
	if (verticesPending > 0) {
		auto vertexSpan = gsl::span<char>(vertexBuffer.data(), verticesPending * materialPending->getDefinition().getVertexStride());
		auto indexSpan = gsl::span<const IndexType>(indexBuffer.data(), indicesPending);
		executeDrawPrimitives(*materialPending, verticesPending, vertexSpan, indexSpan, PrimitiveType::Triangle, allIndicesAreQuads);
	}

	resetPending();
}

void Painter::resetPending()
{
	bytesPending = 0;
	verticesPending = 0;
	indicesPending = 0;
	allIndicesAreQuads = true;
	if (materialPending) {
		Material::resetBindCache();
		materialPending.reset();
	}
	pendingDebugGroupStack = curDebugGroupStack;
}

void Painter::executeDrawPrimitives(const Material& material, size_t numVertices, gsl::span<const char> vertexData, gsl::span<const IndexType> indices, PrimitiveType primitiveType, bool allIndicesAreQuads)
{
	HalleyAssertDev(primitiveType == PrimitiveType::Triangle);

	ProfilerEvent event(ProfilerEventType::PainterDrawCall, "", reinterpret_cast<uint64_t>(this));

	size_t commandIdx = 0;
	if (recordingSnapshot) {
		commandIdx = recordingSnapshot->getNumCommands();
		recordingSnapshot->draw(material, numVertices, vertexData, indices, primitiveType, allIndicesAreQuads, curDebugGroupStack.empty() ? String::emptyString() : curDebugGroupStack.back());
		recordTimestamp(TimestampType::CommandStart, commandIdx);
	}

	startDrawCall();

	// Load vertices
	setVertices(material.getDefinition(), numVertices, vertexData.data(), indices.size(), indices.data(), allIndicesAreQuads);
	
	// Load material uniforms and buffers
	setMaterialData(material);

	// Go through each pass
	for (int i = 0; i < material.getDefinition().getNumPasses(); i++) {
		if (material.isPassEnabled(i)) {
			// Bind pass
			if (material.bind(i)) {
				setMaterialPass(material, i);
				setStructuredBuffers(material, i);
			}

			if (recordingSnapshot) {
				recordTimestamp(TimestampType::CommandSetupDone, commandIdx);
			}

			// Draw
			drawTriangles(indices.size());

			// Log stats
			if (logging) {
				nDrawCalls++;
				nTriangles += indices.size() / 3;
				nVertices += numVertices;
			}
		}
	}

	endDrawCall();

	if (recordingSnapshot) {
		recordTimestamp(TimestampType::CommandEnd, commandIdx);
	}
}

void Painter::setStructuredBuffers(const Material& material, int passN)
{
	const auto& bufDefs = material.getDefinition().getStructuredBuffers();
	for (size_t i = 0; i < bufDefs.size(); ++i) {
		const auto& bufDef = bufDefs[i];
		if (auto matStructuredBuf = material.tryGetStructuredBuffer(static_cast<int>(i))) {
			bindStructuredBuffer(i, bufDef, getStructuredBuffer(*matStructuredBuf, bufDef), passN);
		} else if (!bufDef.getAutoBindSemantic().isEmpty()) {
			bindStructuredBuffer(i, bufDef, getStructuredBuffer(bufDef.getAutoBindSemantic()), passN);
		} else {
			Logger::logError("Binding empty structured buffer for material " + material.getDefinition().getAssetId());
			bindStructuredBuffer(i, bufDef, getStructuredBuffer({}, bufDef), passN);
		}
	}
}

IndexType* Painter::getStandardQuadIndices(size_t numQuads)
{
	size_t sz = numQuads * 6;
	size_t oldSize = stdQuadIndexCache.size();

	if (oldSize < sz) {
		stdQuadIndexCache.resize(sz);
		IndexType pos = static_cast<IndexType>(oldSize * 2 / 3);
		for (size_t i = oldSize; i < sz; i += 6) {
			// A-----B
			// |     |
			// D-----C
			// ABC
			stdQuadIndexCache[i] = pos;
			stdQuadIndexCache[i + 1] = pos + 1;
			stdQuadIndexCache[i + 2] = pos + 2;
			// CDA
			stdQuadIndexCache[i + 3] = pos + 2;
			stdQuadIndexCache[i + 4] = pos + 3;
			stdQuadIndexCache[i + 5] = pos;
			pos += 4;
		}
	}

	return stdQuadIndexCache.data();
}

void Painter::generateQuadIndices(IndexType pos, size_t numQuads, IndexType* target) const
{
	size_t numIndices = numQuads * 6;
	for (size_t i = 0; i < numIndices; i += 6) {
		// A-----B
		// |     |
		// D-----C
		// ABC
		target[i] = pos;
		target[i + 1] = pos + 1;
		target[i + 2] = pos + 2;
		// CDA
		target[i + 3] = pos + 2;
		target[i + 4] = pos + 3;
		target[i + 5] = pos;
		pos += 4;
	}
}

size_t Painter::generateFanIndices(IndexType pos, size_t numTriangles, IndexType* target) const
{
	size_t dst = 0;
	for (IndexType i = 0; i < static_cast<IndexType>(numTriangles); ++i) {
		target[dst] = pos;
		target[dst + 1] = pos + 1 + i;
		target[dst + 2] = pos + 2 + i;
		dst += 3;
	}
	return dst;
}

RenderTarget& Painter::getActiveRenderTarget()
{
	HalleyAssertDev(activeRenderTarget);
	return *activeRenderTarget;
}

const RenderTarget* Painter::tryGetActiveRenderTarget() const
{
	return activeRenderTarget;
}

const Vector<String>& Painter::getPendingDebugGroupStack() const
{
	return pendingDebugGroupStack;
}

void Painter::generateQuadIndicesOffset(IndexType pos, IndexType lineStride, IndexType* target)
{
	// A-----B
	// |     |
	// C-----D
	// ABD
	target[0] = pos;
	target[1] = pos + 1;
	target[2] = pos + lineStride + 1;
	// DCA
	target[3] = pos + lineStride + 1;
	target[4] = pos + lineStride;
	target[5] = pos;
}

void Painter::updateProjection()
{
	ProfilerEvent event(ProfilerEventType::PainterUpdateProjection, "", reinterpret_cast<uint64_t>(this));
	
	const bool flip = activeRenderTarget->getProjectionFlipVertical();
	camera.updateProjection(flip);
	projection = camera.getProjection();

	const auto clipSpaceScale = Vector2f(1.0f, flip ? 1.0f : -1.0f);

	auto viewPortSize = (Vector2f(camera.getActiveViewPort().getSize()) / Vector2f(2, 2)).ceil() * Vector2f(2, 2);

	const auto oldHash = halleyGlobalMaterial->getFullHash();
	halleyGlobalMaterial->set("u_mvp", projection);
	halleyGlobalMaterial->set("u_clipSpaceScale", clipSpaceScale);
	halleyGlobalMaterial->set("u_viewPortSize", viewPortSize);
	onUpdateProjection(*halleyGlobalMaterial, oldHash != halleyGlobalMaterial->getFullHash());
}

void Painter::updateClip()
{
	Rect4i finalRect = viewPort;
	if (pendingClip) {
		finalRect = (pendingClip.value() + viewPort.getTopLeft()).intersection(viewPort);

		const auto p1 = Vector2i::min(Vector2i::max(finalRect.getTopLeft(), viewPort.getTopLeft()), viewPort.getBottomRight());
		const auto p2 = Vector2i::min(Vector2i::max(finalRect.getBottomRight(), viewPort.getTopLeft()), viewPort.getBottomRight());
		finalRect = Rect4i(p1, p2);
	}
	const Rect4i targetClip = getRectangleForActiveRenderTarget(finalRect);
	const bool enableClip = finalRect != activeRenderTarget->getViewPort();
	const std::optional<Rect4i> dstClip = enableClip ? targetClip : std::optional<Rect4i>();

	if (curClip != dstClip) {
		curClip = dstClip;

		flushPending();
		setClip(targetClip, enableClip);
		if (recordingSnapshot) {
			recordingSnapshot->setClip(targetClip, enableClip);
		}
	}
}

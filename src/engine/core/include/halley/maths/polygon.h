/*****************************************************************\
           __
          / /
		 / /                     __  __
		/ /______    _______    / / / / ________   __       __
	   / ______  \  /_____  \  / / / / / _____  | / /      / /
	  / /      | / _______| / / / / / / /____/ / / /      / /
	 / /      / / / _____  / / / / / / _______/ / /      / /
	/ /      / / / /____/ / / / / / / |______  / |______/ /
   /_/      /_/ |________/ / / / /  \_______/  \_______  /
                          /_/ /_/                     / /
			                                         / /
		       High Level Game Framework            /_/

  ---------------------------------------------------------------

  Copyright (c) 2007-2011 - Rodrigo Braz Monteiro.
  This file is subject to the terms of halley_license.txt.

\*****************************************************************/


#pragma once

#include <halley/data_structures/vector.h>
#include "vector2.h"
#include "rect.h"
#include "circle.h"
#include "line.h"
#include "halley/bytes/config_node_serializer_base.h"

namespace Halley {
	class Triangle;
	class Random;
	class Ray;
	class LineSegment;

	using Vertex = Vector2f;
	using VertexList = Vector<Vertex>;

	class Polygon {
	public:
		struct CollisionResult {
			Vector2f normal;
			float distance = 0;
			bool collided = false;
			bool fastFail = false;
		};

		enum class SATClassification {
			Separate,
			Overlap,
			Contains,
			IsContainedBy
		};
		
		Polygon();
		Polygon(VertexList vertices);
		Polygon(Rect4f rect);
		explicit Polygon(const ConfigNode& node);

		Polygon(const Polygon& other) = default;
		Polygon(Polygon&& other) noexcept = default;
		Polygon& operator=(const Polygon& other) = default;
		Polygon& operator=(Polygon&& other) noexcept = default;

		size_t getSizeBytes() const;

		static Polygon makePolygon(Vector2f origin, float w, float h);

		bool isPointInside(Vector2f point) const;
		bool isPointOnEdge(Vector2f point, float epsilon) const;

		bool collide(const Polygon &param, Vector2f *translation= nullptr, Vector2f *collisionPoint= nullptr) const;
		Vector2f getClosestPoint(Vector2f p, float anisotropy = 1.0f) const; // All Y coordinates are multiplied by anisotropy

		SATClassification classify(const Polygon& other, float epsilon = 0.0001f) const;
		static SATClassification classifyConvex(gsl::span<const Vector2f> vsA, gsl::span<const Vector2f> vsB, float epsilon = 0.0001f);
		SATClassification classify(const LineSegment& line) const;

		void setVertices(VertexList vertices);
		const VertexList& getVertices() const { return vertices; }
		const size_t getNumSides() const { return vertices.size(); }
		LineSegment getEdge(size_t idx) const;

		std::optional<size_t> findEdge(const LineSegment& edge, float epsilon) const;
		std::optional<size_t> findEdgeSameDir(const LineSegment& edge, float epsilon) const;
		std::optional<size_t> findEdgeOppositeDir(const LineSegment& edge, float epsilon) const;

		float getShortestEdgeLength() const;
		float getLongestEdgeLength() const;
		float getPerimeter() const;
		
		void rotate(Angle<float> angle);
		void rotateAndScale(Angle<float> angle, Vector2f scale);
		void scale(Vector2f scale);
		void expand(float amount, float truncateThreshold = 0.0f);
		void invertWinding();

		Polygon convolution(const Polygon& other) const;
		
		bool isConvex() const { return convex; }
		bool isClockwise() const { return clockwise; }
		bool isValid() const { return valid; }

		Vector<Polygon> splitIntoConvex(bool allowSimplify = true) const;
		bool splitIntoConvex(Vector<Polygon>& output, bool allowSimplify = true) const;
		std::optional<Vector<Polygon>> subtract(const Polygon& other) const;
		void simplify(float epsilon = 0.0001f);
		Vector<Polygon> splitConvexIntoMaxSides(size_t maxSides) const;
		Vector<Polygon> splitConvexByLine(const Line& line) const;

		const Rect4f& getAABB() const { return aabb; }
		const Circle& getBoundingCircle() const { return circle; }
		Vector2f getCentre() const;

		void translate(Vector2f offset);

		// Returns the distance from circlePos, along moveDir, until the collision point, and the collision normal.
		// Only returns a value if a collision is found between start pos and up to move len away
		CollisionResult getCollisionWithSweepingCircle(Vector2f circlePos, float radius, Vector2f moveDir, float moveLen) const;
		CollisionResult getCollisionWithSweepingEllipse(Vector2f circlePos, Vector2f radius, Vector2f moveDir, float moveLen) const;

		float getDistanceTo(Vector2f point, float anisotropy = 1.0f) const;
		float getSignedDistanceTo(Vector2f point, float anisotropy = 1.0f) const;
		float getDistanceTo(const Line& line) const;
		float getDistanceTo(const LineSegment& line) const;

		bool operator==(const Polygon& other) const;
		bool operator!=(const Polygon& other) const;

		ConfigNode toConfigNode() const;

		void serialize(Serializer& s) const;
		void deserialize(Deserializer& s);

		std::optional<size_t> getExitEdge(const Ray& ray, size_t startFromEdge = 0) const;

		float getArea() const { return area; }

		String toString() const;

		Vector2f getRandomPoint(Random& rng) const;
		Vector2f getRandomPointAtMinDistanceFromOthers(Random& rng, float minDistance, gsl::span<const Vector2f> otherPoints, size_t maxAttempts = 10) const;
		static Vector2f getRandomPoint(gsl::span<const Polygon> polygons, Random& rng);
		static Vector2f getRandomPointAtMinDistanceFromOthers(gsl::span<const Polygon> polygons, Random& rng, float minDistance, gsl::span<const Vector2f> otherPoints, size_t maxAttempts = 10);

		static size_t pickRandomPolygonIdxByArea(gsl::span<const Polygon> polygons, Random& rng);
		static const Polygon& pickRandomPolygonByArea(gsl::span<const Polygon> polygons, Random& rng);
		
		Vector<Triangle> triangulate() const;
		void triangulate(Vector<Triangle>& dst) const;

		static VertexList makeConvexHull(VertexList vs);
		static VertexList cropPolygon(gsl::span<const Vector2f> vs, Rect4f bounds);
		static VertexList cropPolygonAxis(gsl::span<const Vector2f> vs, Range<float> bounds, int axis);

	private:
		Circle circle;
		VertexList vertices;
		bool convex = false;
		bool clockwise = false;
		bool valid = false;
		float area = 0;
		Rect4f aabb;

		bool isPointInsideConvex(Vector2f point) const;
		bool isPointInsideConcave(Vector2f point) const;

		bool collideConvex(const Polygon &param, Vector2f *translation= nullptr, Vector2f *collisionPoint= nullptr) const;

		Range<float> project(Vector2f axis) const;
		static Range<float> project(gsl::span<const Vector2f> vs, Vector2f axis);
		void unproject(const Vector2f &axis,const float point,Vector<Vector2f> &ver) const;
		void realize();
		void checkConvex();

		// Split by inserting a new edge between v0 and v1
		std::pair<Polygon, Polygon> doSplit(size_t v0, size_t v1, gsl::span<const Vector2f> insertVertices, bool allowSimplify) const;

		void doSplitConvexIntoMaxSides(size_t maxSides, Vector<Polygon>& output) const;

		// Angle is ABC (B in the middle). Checks against semi-planes defined by AB and BC
		// Returns:
		// 0 if outside
		// 1 if "concave inside" (inside one of the semi-planes, but not both)
		// 2 if "convex inside" (inside both semi-planes)
		static int isInsideAngle(Vector2f a, Vector2f b, Vector2f c, Vector2f p, bool clockwise);
		bool overlapsEdge(LineSegment segment) const;

		std::optional<Vector<Polygon>> subtractOverlapping(const Polygon& other, bool forceConvexOutput) const;
		Vector<Polygon> subtractContained(const Polygon& other) const;
	};

	template<>
	class ConfigNodeSerializer<Polygon> {
	public:
		ConfigNode serialize(const Polygon& polygon, const EntitySerializationContext&);
		Polygon deserialize(const EntitySerializationContext&, const ConfigNode& node);
		void hash(const Polygon& polygon, Hash::Hasher& hasher);
	};
}

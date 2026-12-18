#include "NIParticleModifier.h"

#include "ExceptionUtil.h"
#include "NIParticles.h"
#include "NIParticleSystemController.h"
#include "NIPerParticleData.h"

namespace NI {
	bool ParticleModifier::update(float time, PerParticleData* particle) {
		return vTable.asParticleModifier->update(this, time, particle);
	}

	void ParticleModifier::initialize(PerParticleData* particle) {
		vTable.asParticleModifier->initialize(this, particle);
	}

	bool ParticleModifier::updateNext(float time, PerParticleData* particle) {
		if (nextModifier) {
			return nextModifier->update(time, particle);
		}
		return true;
	}

	bool ParticleBomb::update(float time, PerParticleData* particle) {
#if defined(SE_NI_PARTICLEBOMB_FNADDR_UPDATE) && SE_NI_PARTICLEBOMB_FNADDR_UPDATE > 0
		if (symmetryType == SymmetryType::Spherical && controller && particle) {
			const auto* particleController = static_cast<const ParticleSystemController*>(controller);
			const auto* particles = static_cast<const Particles*>(particleController->target);
			const auto* modelData = particles ? particles->modelData.get() : nullptr;
			if (modelData && modelData->vertex) {
				const Point3 offset = modelData->vertex[particle->index] - position;
				if (offset == Point3::ZEROES) {
					return updateNext(time, particle);
				}
			}
		}

		return _update(this, time, particle);
#else
		throw not_implemented_exception();
#endif
	}

	bool ParticleCollider::update(float time, PerParticleData* particle) {
		return vTable.asParticleCollider->update(this, time, particle);
	}

	ParticleCollider* ParticleCollider::resolve(float initialTime, float* outCollisionTime, PerParticleData* particle) {
		return vTable.asParticleCollider->resolve(this, initialTime, outCollisionTime, particle);
	}

	bool PlanarCollider::isWithinExtent(const Point3& offset, const Point3& axis, float extent) {
		if (!(extent > 0.0f)) {
			return false;
		}

		const float axisLengthSq = axis.dotProduct(&axis);
		if (!(axisLengthSq > 0.0f)) {
			return false;
		}

		const float dot = offset.dotProduct(&axis);
		const float projectedSq = (dot * dot) * axisLengthSq;
		return std::isfinite(projectedSq) && projectedSq < (extent * extent * 0.5f);
	}

	bool PlanarCollider::findHit(const Point3& particlePosition, const Point3& velocity, float remaining, CollisionHit& outHit) const {
		const Point3 normal(planeEquation.x, planeEquation.y, planeEquation.z);
		const float distance = planeEquation.w;

		// A particle starting on the plane hits only when heading into the negative half-space.
		const float side = normal.dotProduct(&particlePosition) - distance;
		const float approach = normal.dotProduct(&velocity);
		const bool approaching = (side * approach < 0.0f) || (side == 0.0f && approach < 0.0f);
		if (!approaching) {
			return false;
		}

		const float hitTime = -side / approach;
		if (!(hitTime >= 0.0f && hitTime <= remaining)) {
			return false;
		}

		const Point3 impactPoint = particlePosition + velocity * hitTime;
		const Point3 offset = impactPoint - position;
		if (!isWithinExtent(offset, xAxis, width) || !isWithinExtent(offset, yAxis, height)) {
			return false;
		}

		const float normalLengthSq = normal.dotProduct(&normal);
		const float normalLength = std::sqrt(normalLengthSq);
		const float xAxisLengthSq = xAxis.dotProduct(&xAxis);
		const float yAxisLengthSq = yAxis.dotProduct(&yAxis);
		if (!(normalLength > 0.0f) || !(xAxisLengthSq > 0.0f) || !(yAxisLengthSq > 0.0f)) {
			return false;
		}

		float scale = position.length();
		scale = std::max(scale, std::fabs(distance) / normalLength);
		scale = std::max(scale, width / xAxisLengthSq);
		scale = std::max(scale, height / yAxisLengthSq);
		if (!std::isfinite(scale)) {
			return false;
		}

		// Project back onto the plane and separate toward the starting side.
		const float error = (normal.dotProduct(&impactPoint) - distance) / normalLengthSq;
		const float margin = scale * CONTACT_MARGIN / normalLength;
		const float push = (side < 0.0f) ? -margin : margin;

		outHit.time = hitTime;
		outHit.point = impactPoint + normal * (push - error);
		outHit.normal = normal;
		return true;
	}

	float SphericalCollider::getRadius() const {
		return radius;
	}

	void SphericalCollider::setRadius(float r) {
		radius = r;
		radiusSquared = r * r;
	}

	bool SphericalCollider::findHit(const Point3& particlePosition, const Point3& velocity, float remaining, bool isLastHit, CollisionHit& outHit) const {
		if (!std::isfinite(radius) || !(radius > 0.0f)) {
			return false;
		}

		const Point3 offset = particlePosition - position;
		const float speedSq = velocity.dotProduct(&velocity);
		const float projection = offset.dotProduct(&velocity);
		if (!std::isfinite(speedSq) || speedSq == 0.0f || (isLastHit && projection >= 0.0f)) {
			return false;
		}

		const float closest = -projection / speedSq;
		const Point3 nearest = offset + velocity * closest;
		const float halfChordSq = (radius * radius) - nearest.dotProduct(&nearest);
		if (!std::isfinite(halfChordSq) || halfChordSq <= 0.0f) {
			return false;
		}

		const float halfTime = std::sqrt(halfChordSq / speedSq);
		const float entry = closest - halfTime;

		// From inside or just after a bounce, use the exit, never the near root.
		const float hitTime = (!isLastHit && entry > 0.0f) ? entry : (closest + halfTime);
		if (!(hitTime > 0.0f && hitTime <= remaining)) {
			return false;
		}

		const Point3 hitNormal = (offset + velocity * hitTime) / radius;
		const float margin = std::max(radius, position.length()) * CONTACT_MARGIN;
		if (!std::isfinite(margin)) {
			return false;
		}

		const float reach = (hitNormal.dotProduct(&velocity) > 0.0f) ? (radius - margin) : (radius + margin);
		const float normalLength = hitNormal.length();
		const Point3 direction = (normalLength > 0.0f) ? (hitNormal / normalLength) : Point3::ZEROES;

		outHit.time = hitTime;
		outHit.point = position + direction * reach;
		outHit.normal = hitNormal;
		return true;
	}
}

#if defined(SE_USE_LUA) && SE_USE_LUA == 1
MWSE_SOL_CUSTOMIZED_PUSHER_DEFINE_NI(NI::ParticleModifier)
MWSE_SOL_CUSTOMIZED_PUSHER_DEFINE_NI(NI::Gravity)
MWSE_SOL_CUSTOMIZED_PUSHER_DEFINE_NI(NI::ParticleBomb)
MWSE_SOL_CUSTOMIZED_PUSHER_DEFINE_NI(NI::ParticleColorModifier)
MWSE_SOL_CUSTOMIZED_PUSHER_DEFINE_NI(NI::ParticleGrowFade)
MWSE_SOL_CUSTOMIZED_PUSHER_DEFINE_NI(NI::ParticleRotation)
MWSE_SOL_CUSTOMIZED_PUSHER_DEFINE_NI(NI::ParticleCollider)
MWSE_SOL_CUSTOMIZED_PUSHER_DEFINE_NI(NI::PlanarCollider)
MWSE_SOL_CUSTOMIZED_PUSHER_DEFINE_NI(NI::SphericalCollider)
#endif

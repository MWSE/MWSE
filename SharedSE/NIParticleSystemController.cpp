#include "NIParticleSystemController.h"

#include "ExceptionUtil.h"
#include "NIParticles.h"
#include "NIPerParticleData.h"

namespace NI {
	thread_local const PerParticleData* ParticleSystemController::activeSpawnParent = nullptr;
	thread_local float ParticleSystemController::activeSpawnAge = 0.0f;

	std::span<PerParticleData> ParticleSystemController::getPerParticleData() {
		if (particleData == nullptr) {
			return {};
		}
		return { particleData, particleDataCount };
	}

	void ParticleSystemController::particleUpdate(float time, float timeModifier, PerParticleData* particle, ParticlesData* particlesData) {
		const float dt = time - scaledLastTime;
		particle->age += dt;
		const float modifierTime = time + timeModifier;

		// Preserve strict age > lifeSpan so equality and NaN survive into modifiers.
		if (particle->age > particle->lifeSpan) {
			if (spawnOnDeath) {
				const float overshoot = particle->age - particle->lifeSpan;
				spawnParticlesWithAge(modifierTime, modifierTime - overshoot, overshoot, particle);
			}
			removeParticle(particle);
			return;
		}

		if (particleModifiers) {
			particleModifiers->update(modifierTime, particle);
		}

		if (!particleColliders) {
			if (particlesData && particlesData->vertex) {
				Point3& vertexPosition = particlesData->vertex[particle->index];
				vertexPosition = vertexPosition + particle->velocity * dt;
			}
			particle->lastUpdate = time;
			return;
		}

		if (!sweepCollisions(modifierTime, dt, particle, particlesData)) {
			return;
		}

		particle->lastUpdate = time;
	}

	ParticleCollider* ParticleSystemController::findEarliestCollision(const Point3& position, const Point3& velocity, float remaining, const ParticleCollider* lastHitCollider, ParticleCollider::CollisionHit& outHit) const {
		ParticleCollider* bestCollider = nullptr;

		for (ParticleModifier* modifier = particleColliders.get(); modifier != nullptr; modifier = modifier->nextModifier.get()) {
			if (!modifier->isInstanceOfType(RTTIStaticPtr::NiParticleCollider)) {
				continue;
			}

			auto* collider = static_cast<ParticleCollider*>(modifier);
			const bool isLastHit = (collider == lastHitCollider);
			ParticleCollider::CollisionHit candidateHit{};
			bool hasHit = false;

			if (collider->isInstanceOfType(RTTIStaticPtr::NiPlanarCollider)) {
				// A plane needs another impact to turn the particle back toward it.
				if (!isLastHit) {
					hasHit = static_cast<const PlanarCollider*>(collider)->findHit(
						position,
						velocity,
						remaining,
						candidateHit
					);
				}
			}
			else if (collider->isInstanceOfType(RTTIStaticPtr::NiSphericalCollider)) {
				hasHit = static_cast<const SphericalCollider*>(collider)->findHit(
					position,
					velocity,
					remaining,
					isLastHit,
					candidateHit
				);
			}

			// Equal times keep the first collider in authored chain order.
			if (hasHit && (!bestCollider || candidateHit.time < outHit.time)) {
				bestCollider = collider;
				outHit = candidateHit;
			}
		}

		return bestCollider;
	}

	void ParticleSystemController::sweepBirthDisplacement(Point3& position, Point3& velocity, float duration) const {
		// Sweep the initial child displacement kinematically without triggering
		// Lua spawn/die flags mid-allocation (which would invalidate the outer
		// SpawnParticles slot count, cursor, or impact budget).
		float remaining = duration;
		const ParticleCollider* lastHitCollider = nullptr;

		for (int impactCount = 0; impactCount < MAX_COLLISION_IMPACTS; ++impactCount) {
			if (!(remaining > 0.0f)) {
				return;
			}

			ParticleCollider::CollisionHit bestHit{};
			const ParticleCollider* bestCollider = findEarliestCollision(
				position,
				velocity,
				remaining,
				lastHitCollider,
				bestHit
			);

			if (!bestCollider) {
				position = position + velocity * remaining;
				return;
			}

			remaining -= bestHit.time;
			position = bestHit.point;

			const float twoDot = 2.0f * velocity.dotProduct(&bestHit.normal);
			velocity = (velocity - bestHit.normal * twoDot) * bestCollider->restitution;

			lastHitCollider = bestCollider;
		}
	}

	bool ParticleSystemController::sweepCollisions(float modifierTime, float dt, PerParticleData* particle, ParticlesData* particlesData) {
		if (!particlesData || !particlesData->vertex) {
			return true;
		}

		float remaining = dt;
		float currentTime = scaledLastTime;
		const ParticleCollider* lastHitCollider = nullptr;

		for (int impactCount = 0; impactCount < MAX_COLLISION_IMPACTS; ++impactCount) {
			if (!(remaining > 0.0f)) {
				return true;
			}

			ParticleCollider::CollisionHit bestHit{};
			ParticleCollider* bestCollider = findEarliestCollision(
				particlesData->vertex[particle->index],
				particle->velocity,
				remaining,
				lastHitCollider,
				bestHit
			);

			if (!bestCollider) {
				Point3& vertexPosition = particlesData->vertex[particle->index];
				vertexPosition = vertexPosition + particle->velocity * remaining;
				return true;
			}

			const float hitTime = currentTime + bestHit.time;
			remaining -= bestHit.time;
			currentTime = hitTime;

			bestCollider->collisionPoint = bestHit.point;
			bestCollider->collisionTime = hitTime;
			particlesData->vertex[particle->index] = bestHit.point;

			// Keep whole-vector restitution using the authored plane normal or radial sphere normal.
			const float twoDot = 2.0f * particle->velocity.dotProduct(&bestHit.normal);
			particle->velocity = (particle->velocity - bestHit.normal * twoDot) * bestCollider->restitution;

			if (bestCollider->spawnOnCollide) {
				spawnParticlesWithAge(modifierTime, modifierTime - remaining, remaining, particle);
			}

			if (bestCollider->dieOnCollide) {
				removeParticle(particle);
				return false;
			}

			lastHitCollider = bestCollider;
		}

		// Impact budget exhausted: hold at the last contact with the reflected velocity.
		return true;
	}

	void ParticleSystemController::removeParticle(PerParticleData* particle) {
#if defined(SE_NI_PARTICLESYSTEMCONTROLLER_FNADDR_REMOVEPARTICLE) && SE_NI_PARTICLESYSTEMCONTROLLER_FNADDR_REMOVEPARTICLE > 0
		_removeParticle(this, particle);
#else
		throw not_implemented_exception();
#endif
	}

	void ParticleSystemController::spawnParticles(float time, float spawnTime, PerParticleData* particle) {
#if defined(SE_NI_PARTICLESYSTEMCONTROLLER_FNADDR_SPAWNPARTICLES) && SE_NI_PARTICLESYSTEMCONTROLLER_FNADDR_SPAWNPARTICLES > 0
		_spawnParticles(this, time, spawnTime, particle);
#else
		throw not_implemented_exception();
#endif
	}

	void ParticleSystemController::spawnParticlesWithAge(float time, float spawnTime, float childAge, PerParticleData* particle) {
		const PerParticleData* previousParent = activeSpawnParent;
		const float previousAge = activeSpawnAge;
		activeSpawnParent = particle;
		activeSpawnAge = childAge;
		spawnParticles(time, spawnTime, particle);
		activeSpawnParent = previousParent;
		activeSpawnAge = previousAge;
	}

	PerParticleData* ParticleSystemController::addNewParticle(float time, float lastTime, Matrix33* targetToEmitterRotate, Point3* targetAccum, PerParticleData* oldParticle) {
		if (oldParticle) {
			return addNewChildParticle(time, lastTime, oldParticle);
		}
#if defined(SE_NI_PARTICLESYSTEMCONTROLLER_FNADDR_ADDNEWPARTICLE) && SE_NI_PARTICLESYSTEMCONTROLLER_FNADDR_ADDNEWPARTICLE > 0
		return _addNewParticle(this, time, lastTime, targetToEmitterRotate, targetAccum, oldParticle);
#else
		throw not_implemented_exception();
#endif
	}

	PerParticleData* ParticleSystemController::addNewChildParticle(float time, float lastTime, PerParticleData* oldParticle) {
		if (lastTime > time) {
			lastTime -= (highKeyFrame - lowKeyFrame) * frequency;
		}

		if (!target || !target->isInstanceOfType(RTTIStaticPtr::NiParticles)) {
			return nullptr;
		}

		auto* particles = static_cast<Particles*>(target);
		auto* particlesData = particles->getModelData().get();
		if (!particlesData || !particleData) {
			return nullptr;
		}

		PerParticleData* newParticle = &particleData[activeParticleCount];
		const unsigned short newIndex = particlesData->activeCount;
		newParticle->index = newIndex;
		particlesData->setActiveParticleCount(newIndex + 1);
		++activeParticleCount;

		// Preserve Morrowind's RNG draw order: speed, polar angle, azimuth, lifespan.
		const float parentSpeed = oldParticle->velocity.length();
		const float childSpeed = (1.0f + randomUnit() * spawnSpeedChaos) * parentSpeed;

		constexpr float PI = 3.14159265358979323846f;
		constexpr float TWO_PI = 2.0f * PI;
		const float polarAngle = randomUnit() * spawnDirectionChaos * PI;
		const float azimuthAngle = randomUnit() * TWO_PI;

		const float sinPolar = std::sin(polarAngle);
		const float cosPolar = std::cos(polarAngle);
		const float sinAzimuth = std::sin(azimuthAngle);
		const float cosAzimuth = std::cos(azimuthAngle);
		const Point3 localDirection(
			cosAzimuth * sinPolar,
			sinAzimuth * sinPolar,
			cosPolar
		);

		const Point3 parentAxis = (parentSpeed > 0.0f) ? (oldParticle->velocity / parentSpeed) : Point3::ZEROES;
		Point3 childVelocity = rotateSpawnDirectionFromZ(parentAxis, localDirection) * childSpeed;

		const float childLifeSpan = (randomUnit() - 0.5f) * lifespanVariance + lifespan;
		const float childAge = (oldParticle == activeSpawnParent) ? activeSpawnAge : (time - lastTime);

		const unsigned short parentIndex = oldParticle->index;
		if (particlesData->vertex) {
			Point3 childPosition = particlesData->vertex[parentIndex];
			if (particleColliders) {
				sweepBirthDisplacement(childPosition, childVelocity, childAge);
			}
			else {
				childPosition = childPosition + childVelocity * childAge;
			}
			particlesData->vertex[newIndex] = childPosition;
		}

		newParticle->velocity = childVelocity;
		newParticle->rotationAxis = oldParticle->rotationAxis;
		newParticle->age = childAge;
		newParticle->lifeSpan = childLifeSpan;
		newParticle->generation = oldParticle->generation + 1;

		if (particlesData->normal) {
			particlesData->normal[newIndex] = particlesData->normal[parentIndex];
		}
		if (particlesData->color) {
			particlesData->color[newIndex] = particlesData->color[parentIndex];
		}
		if (particlesData->sizes) {
			particlesData->sizes[newIndex] = particlesData->sizes[parentIndex];
		}

		newParticle->lastUpdate = time - childAge;

		if (particleModifiers) {
			particleModifiers->initialize(newParticle);
		}

		return newParticle;
	}

	Point3 ParticleSystemController::rotateSpawnDirectionFromZ(const Point3& axis, const Point3& local) {
		// Rotate by pi around X in the antiparallel case to preserve handedness.
		if (axis.z <= -1.0f + 1e-6f) {
			return Point3(local.x, -local.y, -local.z);
		}

		const float projection = axis.x * local.x + axis.y * local.y;

		// Near -Z, adding 1 to the rounded cosine loses enough precision to
		// change the child's speed. Use sin^2(theta) / (1 - cos(theta)) there.
		const float denominator = (axis.z < 0.0f)
			? ((axis.x * axis.x + axis.y * axis.y) / (1.0f - axis.z))
			: (1.0f + axis.z);
		const float factor = local.z - projection / denominator;

		return Point3(
			local.x + axis.x * factor,
			local.y + axis.y * factor,
			axis.z * local.z - projection
		);
	}

	float ParticleSystemController::randomUnit() {
#if defined(SE_NI_FNADDR_RAND) && SE_NI_FNADDR_RAND > 0
		const auto engineRand = reinterpret_cast<int(__cdecl* const*)()>(SE_NI_FNADDR_RAND);
		constexpr float RAND_UNIT_SCALE = 1.0f / 32767.0f;
		return static_cast<float>((*engineRand)()) * RAND_UNIT_SCALE;
#else
		throw not_implemented_exception();
#endif
	}

	PerParticleData* BSPArrayController::addNewParticle(float time, float lastTime, Matrix33* targetToEmitterRotate, Point3* targetAccum, PerParticleData* oldParticle) {
		if (oldParticle) {
			return addNewChildParticle(time, lastTime, oldParticle);
		}
#if defined(SE_NI_BSPARRAYCONTROLLER_FNADDR_ADDNEWPARTICLE) && SE_NI_BSPARRAYCONTROLLER_FNADDR_ADDNEWPARTICLE > 0
		return _addNewParticle(this, time, lastTime, targetToEmitterRotate, targetAccum, oldParticle);
#else
		throw not_implemented_exception();
#endif
	}
}

#if defined(SE_USE_LUA) && SE_USE_LUA == 1
MWSE_SOL_CUSTOMIZED_PUSHER_DEFINE_NI(NI::ParticleSystemController)
#endif

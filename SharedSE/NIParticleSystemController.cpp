#include "NIParticleSystemController.h"

#include "ExceptionUtil.h"
#include "NIParticles.h"
#include "NIPerParticleData.h"

namespace NI {
	std::span<PerParticleData> ParticleSystemController::getPerParticleData() {
		if (particleData == nullptr) {
			return {};
		}
		return { particleData, particleDataCount };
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
		const float childAge = time - lastTime;

		const unsigned short parentIndex = oldParticle->index;
		if (particlesData->vertex) {
			Point3 childPosition = particlesData->vertex[parentIndex] + childVelocity * childAge;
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

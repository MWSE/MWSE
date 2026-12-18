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
}

#if defined(SE_USE_LUA) && SE_USE_LUA == 1
MWSE_SOL_CUSTOMIZED_PUSHER_DEFINE_NI(NI::ParticleSystemController)
#endif

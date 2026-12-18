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
}

#if defined(SE_USE_LUA) && SE_USE_LUA == 1
MWSE_SOL_CUSTOMIZED_PUSHER_DEFINE_NI(NI::ParticleSystemController)
#endif

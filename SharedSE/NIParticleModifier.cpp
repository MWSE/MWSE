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

	float SphericalCollider::getRadius() const {
		return radius;
	}

	void SphericalCollider::setRadius(float r) {
		radius = r;
		radiusSquared = r * r;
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

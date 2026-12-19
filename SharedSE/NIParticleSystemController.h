#pragma once

#include "NITimeController.h"
#include "NIParticleModifier.h"
#include "NIPoint3.h"

namespace NI {
	struct Matrix33;
	struct ParticlesData;
	struct PerParticleData;

	struct ParticleSystemController_vTable : TimeController_vTable {
		void(__thiscall* computeStaticTargetBound)(ParticleSystemController*); // 0x48
		PerParticleData* (__thiscall* addNewParticle)(ParticleSystemController*, float, float, Matrix33*, Point3*, PerParticleData*); // 0x4C
	};
	static_assert(sizeof(ParticleSystemController_vTable) == 0x50, "NI::ParticleSystemController_vTable failed size validation");

	struct ParticleSystemController : TimeController {
		static constexpr int MAX_COLLISION_IMPACTS = 8;

		float scaledLastTime; // 0x34
		float speed; // 0x38
		float speedVariation; // 0x3C
		float declinationAngle; // 0x40
		float declinationAngleVariation; // 0x44
		float planarAngle; // 0x48
		float planarAngleVariation; // 0x4C
		Point3 initialNormal; // 0x50
		PackedColor initialColor; // 0x5C
		float initialSize; // 0x60
		float emitStartTime; // 0x64
		float emitStopTime; // 0x68
		bool resetParticleSystem; // 0x6C
		float birthRate; // 0x70
		float lifespan; // 0x74
		float lifespanVariance; // 0x78
		bool useBirthRate; // 0x7C
		bool spawnOnDeath; // 0x7D
		float emitterWidth; // 0x80
		float emitterHeight; // 0x84
		float emitterDepth; // 0x88
		Pointer<Object> emitter; // 0x8C
		unsigned short spawnGenerationsCount; // 0x90
		float spawnPercentage; // 0x94
		unsigned short spawnMultiplier; // 0x98
		float spawnSpeedChaos; // 0x9C
		float spawnDirectionChaos; // 0xA0
		unsigned short particleDataCount; // 0xA4
		unsigned short activeParticleCount; // 0xA6
		unsigned short currentParticleIndex; // 0xA8
		PerParticleData* particleData; // 0xAC
		Pointer<Object> emitterModifiers; // 0xB0
		Pointer<ParticleModifier> particleModifiers; // 0xB4
		Pointer<ParticleCollider> particleColliders; // 0xB8
		bool staticBounds; // 0xBC
		bool firstTime; // 0xBD
		float lastEmit; // 0xC0

		std::span<PerParticleData> getPerParticleData();

		void particleUpdate(float time, float timeModifier, PerParticleData* particle, ParticlesData* particlesData);
		void removeParticle(PerParticleData* particle);
		void spawnParticles(float time, float spawnTime, PerParticleData* particle);
		PerParticleData* addNewParticle(float time, float lastTime, Matrix33* targetToEmitterRotate, Point3* targetAccum, PerParticleData* oldParticle);

#if defined(SE_NI_PARTICLESYSTEMCONTROLLER_FNADDR_PARTICLEUPDATE) && SE_NI_PARTICLESYSTEMCONTROLLER_FNADDR_PARTICLEUPDATE > 0
		static constexpr auto _particleUpdate = reinterpret_cast<void(__thiscall*)(ParticleSystemController*, float, float, PerParticleData*, ParticlesData*)>(SE_NI_PARTICLESYSTEMCONTROLLER_FNADDR_PARTICLEUPDATE);
#endif
#if defined(SE_NI_PARTICLESYSTEMCONTROLLER_FNADDR_REMOVEPARTICLE) && SE_NI_PARTICLESYSTEMCONTROLLER_FNADDR_REMOVEPARTICLE > 0
		static constexpr auto _removeParticle = reinterpret_cast<void(__thiscall*)(ParticleSystemController*, PerParticleData*)>(SE_NI_PARTICLESYSTEMCONTROLLER_FNADDR_REMOVEPARTICLE);
#endif
#if defined(SE_NI_PARTICLESYSTEMCONTROLLER_FNADDR_SPAWNPARTICLES) && SE_NI_PARTICLESYSTEMCONTROLLER_FNADDR_SPAWNPARTICLES > 0
		static constexpr auto _spawnParticles = reinterpret_cast<void(__thiscall*)(ParticleSystemController*, float, float, PerParticleData*)>(SE_NI_PARTICLESYSTEMCONTROLLER_FNADDR_SPAWNPARTICLES);
#endif
#if defined(SE_NI_PARTICLESYSTEMCONTROLLER_FNADDR_ADDNEWPARTICLE) && SE_NI_PARTICLESYSTEMCONTROLLER_FNADDR_ADDNEWPARTICLE > 0
		static constexpr auto _addNewParticle = reinterpret_cast<PerParticleData* (__thiscall*)(ParticleSystemController*, float, float, Matrix33*, Point3*, PerParticleData*)>(SE_NI_PARTICLESYSTEMCONTROLLER_FNADDR_ADDNEWPARTICLE);
#endif

	protected:
		ParticleCollider* findEarliestCollision(const Point3& position, const Point3& velocity, float remaining, const ParticleCollider* lastHitCollider, ParticleCollider::CollisionHit& outHit) const;
		void sweepBirthDisplacement(Point3& position, Point3& velocity, float duration) const;
		bool sweepCollisions(float modifierTime, float dt, PerParticleData* particle, ParticlesData* particlesData);
		void spawnParticlesWithAge(float time, float spawnTime, float childAge, PerParticleData* particle);
		PerParticleData* addNewChildParticle(float time, float lastTime, PerParticleData* oldParticle);

		static Point3 rotateSpawnDirectionFromZ(const Point3& axis, const Point3& local);
		static float randomUnit();

		static thread_local const PerParticleData* activeSpawnParent;
		static thread_local float activeSpawnAge;
	};
	static_assert(sizeof(ParticleSystemController) == 0xC4, "NI::ParticleSystemController failed size validation");

	struct BSPArrayController : ParticleSystemController {
		PerParticleData* addNewParticle(float time, float lastTime, Matrix33* targetToEmitterRotate, Point3* targetAccum, PerParticleData* oldParticle);

#if defined(SE_NI_BSPARRAYCONTROLLER_FNADDR_ADDNEWPARTICLE) && SE_NI_BSPARRAYCONTROLLER_FNADDR_ADDNEWPARTICLE > 0
		static constexpr auto _addNewParticle = reinterpret_cast<PerParticleData* (__thiscall*)(BSPArrayController*, float, float, Matrix33*, Point3*, PerParticleData*)>(SE_NI_BSPARRAYCONTROLLER_FNADDR_ADDNEWPARTICLE);
#endif
	};
}

#if defined(SE_USE_LUA) && SE_USE_LUA == 1
MWSE_SOL_CUSTOMIZED_PUSHER_DECLARE_NI(NI::ParticleSystemController)
#endif

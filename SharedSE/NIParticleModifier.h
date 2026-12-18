#pragma once

#include "NIObject.h"
#include "NIAnimationData.h"
#include "NIPoint3.h"
#include "NIPoint4.h"

namespace NI {
	struct ParticleModifier_vTable : Object_vTable {
		void(__thiscall* addToTarget)(ParticleModifier*, ParticleSystemController*); // 0x2C
		void(__thiscall* removeFromTarget)(ParticleModifier*, ParticleSystemController*); // 0x30
		bool(__thiscall* update)(ParticleModifier*, float, PerParticleData*); // 0x34
		void(__thiscall* initialize)(ParticleModifier*, PerParticleData*); // 0x38
	};
	static_assert(sizeof(ParticleModifier_vTable) == 0x3C, "NI::ParticleModifier_vTable failed size validation");

	struct ParticleModifier : Object {
		Pointer<ParticleModifier> nextModifier; // 0x8
		Object* controller; // 0xC

		bool update(float time, PerParticleData* particle);
		void initialize(PerParticleData* particle);
		bool updateNext(float time, PerParticleData* particle);
	};
	static_assert(sizeof(ParticleModifier) == 0x10, "NI::ParticleModifier failed size validation");

	struct Gravity : ParticleModifier {
		enum class ForceType : unsigned int {
			Planar = 0,
			Spherical = 1,
		};

		float decay; // 0x10
		float force; // 0x14
		ForceType forceType; // 0x18
		Point3 position; // 0x1C
		Point3 direction; // 0x28
	};
	static_assert(sizeof(Gravity) == 0x34, "NI::Gravity failed size validation");

	struct ParticleBomb : ParticleModifier {
		enum class DecayType : unsigned int {
			None = 0,
			Linear = 1,
			Exponential = 2,
		};
		enum class SymmetryType : unsigned int {
			Spherical = 0,
			Cylindrical = 1,
			Planar = 2,
		};

		float decay; // 0x10
		float duration; // 0x14
		float deltaV; // 0x18
		float start; // 0x1C
		DecayType decayType; // 0x20
		SymmetryType symmetryType; // 0x24
		Point3 position; // 0x28
		Point3 direction; // 0x34

		bool update(float time, PerParticleData* particle);

#if defined(SE_NI_PARTICLEBOMB_FNADDR_UPDATE) && SE_NI_PARTICLEBOMB_FNADDR_UPDATE > 0
		static constexpr auto _update = reinterpret_cast<bool(__thiscall*)(ParticleBomb*, float, PerParticleData*)>(SE_NI_PARTICLEBOMB_FNADDR_UPDATE);
#endif
	};
	static_assert(sizeof(ParticleBomb) == 0x40, "NI::ParticleBomb failed size validation");

	struct ParticleColorModifier : ParticleModifier {
		Pointer<ColorData> colorData; // 0x10
	};
	static_assert(sizeof(ParticleColorModifier) == 0x14, "NI::ParticleColorModifier failed size validation");

	struct ParticleGrowFade : ParticleModifier {
		float grow; // 0x10
		float fade; // 0x14
	};
	static_assert(sizeof(ParticleGrowFade) == 0x18, "NI::ParticleGrowFade failed size validation");

	struct ParticleRotation : ParticleModifier {
		bool randomInitialAxis; // 0x10
		Point3 initialAxis; // 0x14
		float rotationSpeed; // 0x20
	};
	static_assert(sizeof(ParticleRotation) == 0x24, "NI::ParticleRotation failed size validation");

	struct ParticleCollider_vTable : Object_vTable {
		void(__thiscall* addToTarget)(ParticleCollider*, ParticleSystemController*); // 0x2C
		void(__thiscall* removeFromTarget)(ParticleCollider*, ParticleSystemController*); // 0x30
		bool(__thiscall* update)(ParticleCollider*, float, PerParticleData*); // 0x34
		void(__thiscall* initialize)(ParticleCollider*, PerParticleData*); // 0x38
		ParticleCollider* (__thiscall* resolve)(ParticleCollider*, float, float*, PerParticleData*); // 0x3C
	};
	static_assert(sizeof(ParticleCollider_vTable) == 0x40, "NI::ParticleCollider_vTable failed size validation");

	struct ParticleCollider : ParticleModifier {
		struct CollisionHit {
			float time;
			Point3 point;
			Point3 normal;
		};

		// Scale separation to the collider so float rounding cannot re-hit the same surface.
		static constexpr float CONTACT_MARGIN = 1e-6f;

		float restitution; // 0x10
		bool spawnOnCollide; // 0x14
		bool dieOnCollide; // 0x15
		Point3 collisionPoint; // 0x18
		float collisionTime; // 0x24

		bool update(float time, PerParticleData* particle);
		ParticleCollider* resolve(float initialTime, float* collisionTime, PerParticleData* particle);
	};
	static_assert(sizeof(ParticleCollider) == 0x28, "NI::ParticleCollider failed size validation");

	struct PlanarCollider : ParticleCollider {
		float height; // 0x28
		float width; // 0x2C
		Point4 planeEquation; // 0x30
		Point3 position; // 0x40
		Point3 xAxis; // 0x4C
		Point3 yAxis; // 0x58

		bool findHit(const Point3& particlePosition, const Point3& velocity, float remaining, CollisionHit& outHit) const;

	private:
		static bool isWithinExtent(const Point3& offset, const Point3& axis, float extent);
	};
	static_assert(sizeof(PlanarCollider) == 0x64, "NI::PlanarCollider failed size validation");

	struct SphericalCollider : ParticleCollider {
		float radius; // 0x28
		float radiusSquared; // 0x2C
		Point3 position; // 0x30

		float getRadius() const;
		void setRadius(float r);
		bool findHit(const Point3& particlePosition, const Point3& velocity, float remaining, bool isLastHit, CollisionHit& outHit) const;
	};
	static_assert(sizeof(SphericalCollider) == 0x3C, "NI::SphericalCollider failed size validation");
}

#if defined(SE_USE_LUA) && SE_USE_LUA == 1
MWSE_SOL_CUSTOMIZED_PUSHER_DECLARE_NI(NI::ParticleModifier)
MWSE_SOL_CUSTOMIZED_PUSHER_DECLARE_NI(NI::Gravity)
MWSE_SOL_CUSTOMIZED_PUSHER_DECLARE_NI(NI::ParticleBomb)
MWSE_SOL_CUSTOMIZED_PUSHER_DECLARE_NI(NI::ParticleColorModifier)
MWSE_SOL_CUSTOMIZED_PUSHER_DECLARE_NI(NI::ParticleGrowFade)
MWSE_SOL_CUSTOMIZED_PUSHER_DECLARE_NI(NI::ParticleRotation)
MWSE_SOL_CUSTOMIZED_PUSHER_DECLARE_NI(NI::ParticleCollider)
MWSE_SOL_CUSTOMIZED_PUSHER_DECLARE_NI(NI::PlanarCollider)
MWSE_SOL_CUSTOMIZED_PUSHER_DECLARE_NI(NI::SphericalCollider)
#endif

#pragma once

#include "TES3Defines.h"
#include "NIPoint3.h"
#include "TES3AnimationGroup.h"

#include "NIDefines.h"
#include "NIPointer.h"

namespace TES3 {
	struct AnimationDataVanilla {
		struct TimingView {
			using value_type = float;
			using iterator = float*;

			AnimationDataVanilla* animationData;

			iterator begin() const;
			iterator end() const;
			size_t size() const;
		};

		struct SequenceGroup {
			NI::Sequence* lower;
			NI::Sequence* upper;
			NI::Sequence* leftArm;

			SequenceGroup() : lower(nullptr), upper(nullptr), leftArm(nullptr) {}
			~SequenceGroup() {}

			NI::Sequence* at(int section);
		};
		static_assert(sizeof(SequenceGroup) == 0xC, "TES3::AnimationAttachment::SequenceGroup failed size validation");

		NI::Node* actorNode; // 0x0
		NI::Node* movementRootNode; // 0x4
		NI::Point3 positionDeltaMovementRoot; // 0x8
		NI::Node* spine1Node; // 0x14
		NI::Node* spine2Node; // 0x18
		float spineAngle; // 0x1C
		NI::Node* headNode; // 0x20
		float headLookTargetAngleX; // 0x24
		float headLookTargetAngleZ; // 0x28
		float headLookAngleX; // 0x2C
		float headLookAngleZ; // 0x30
		float headLookClosestDistance; // 0x34
		AnimGroupID currentAnimGroups[3]; // 0x38
		int currentActionIndices[3]; // 0x3C
		int loopCounts[3]; // 0x48
		unsigned int flags; // 0x54
		float timings[3]; // 0x58
		float deltaTime; // 0x64
		AnimationGroup* animationGroups[150]; // 0x68
		NI::KeyframeManager* manager; // 0x2C0
		SequenceGroup keyframeSources[3]; // 0x2C4
		NI::Geometry* headGeometry; // 0x2E8
		float lipsyncLevel; // 0x2EC
		float timeToNextBlink; // 0x2F0
		float headMorphTiming; // 0x2F4
		float talkMorphStartTime; // 0x2F8
		float talkMorphEndTime; // 0x2FC
		float blinkMorphStartTime; // 0x300
		float blinkMorphEndTime; // 0x304
		int currentAnimGroupSources[3];
		unsigned char animGroupSourceIndices[150]; // 0x314
		short approxRootTravelSpeeds[150]; // 0x3AA
		unsigned short patchedCastSpeed; // 0x4D6 (8.8 fixed point format)
		float movementSpeed; // 0x4D8
		float weaponSpeed; // 0x4DC
		int currentSoundGenIndices[3]; // 0x4E0
		unsigned char animGroupSoundGenCounts[150]; // 0x4EC
		AnimationGroup::SoundGenKey** animGroupSoundGens[150]; // 0x584
		AnimGroupID nextAnimGroup; // 0x7DC
		int nextLoopCount; // 0x7E0

		AnimationDataVanilla() = delete;
		~AnimationDataVanilla() = delete;

		//
		// Other related this-call functions.
		//

		AnimationDataVanilla* ctor();

		void playAnimationGroupForSection(AnimGroupID animationGroup, int bodySection, int startFlag = 0, int loopCount = -1);
		void setHeadNode(NI::Node* head);
		void updateMovementDelta(float timing, NI::Point3* inout_startingPosition, bool dontUpdatePositionDelta);
		void headTracking(Reference* actorRefr, Reference* targetRefr);

		//
		// Custom functions.
		//

		Reference* getReference() const;

		bool triggerPlayAnimationGroupEvent(AnimGroupID& animationGroup, int bodySection, int& startFlag, int& loopCount);
		void playAnimationGroupForSectionVanilla(AnimGroupID animationGroup, int bodySection, int startFlag, int loopCount);
		void playAnimationGroup(AnimGroupID animationGroup, int startFlag = 0, int loopCount = -1);
		void cancelAnimationLoop(bool jumpToLoopEnd);
		void setTiming(AnimGroupID groupId, int bodySection, float t);
		void setCurrentTiming(int bodySection, float t);

		float getCastSpeed() const;
		void setCastSpeed(float speed);

		std::reference_wrapper<decltype(currentAnimGroups)> getCurrentAnimGroups();
		std::reference_wrapper<decltype(currentActionIndices)> getCurrentActionIndices();
		std::reference_wrapper<decltype(loopCounts)> getLoopCounts();
		TimingView getTimings();
		std::reference_wrapper<decltype(animationGroups)> getAnimationGroups();
		std::reference_wrapper<decltype(keyframeSources)> getKeyframeSources();
		std::reference_wrapper<decltype(currentAnimGroupSources)> getCurrentAnimGroupSources();
		std::reference_wrapper<decltype(animGroupSourceIndices)> getAnimGroupSourceIndices();
		std::reference_wrapper<decltype(approxRootTravelSpeeds)> getApproxRootTravelSpeeds();
		std::reference_wrapper<decltype(currentSoundGenIndices)> getCurrentSoundGenIndices();
		std::reference_wrapper<decltype(animGroupSoundGenCounts)> getAnimGroupSoundGenCounts();
		std::reference_wrapper<decltype(animGroupSoundGens)> getAnimGroupSoundGens();

	};
	static_assert(sizeof(AnimationDataVanilla) == 0x7E4, "TES3::AnimationDataVanilla failed size validation");

	struct AnimationData : AnimationDataVanilla {
		struct TargetAnimGroup {
			AnimationGroup* group;
			int sourceIndex;
		};
		struct TemporarySwitchedGroup {
			TargetAnimGroup temporary;
			TargetAnimGroup original;
			std::array<bool, 3> activeSections;
		};

		// These members need to be explicitly constructed in ctor().
		std::vector<SequenceGroup> customSources;
		std::vector<KeyframeDefinition*> customAnimDefinitions;
		std::unordered_map<std::string_view, TargetAnimGroup> namedGroups;
		std::vector<TemporarySwitchedGroup> temporarySwitchedGroups;
		bool ownsOverrideAnimDefinition;

		AnimationData() = delete;
		~AnimationData() = delete;

		//
		// Other related this-call functions.
		//

		AnimationData* ctor();
		void dtor();

		void mergeAnimGroups(AnimationGroup* animGroup, int sourceIndex);
		void playAnimationGroup(AnimGroupID animationGroup, int startFlag = 0, int loopCount = -1);
		void playAnimationGroupForSection(AnimGroupID groupId, int bodySection, int startFlag = 0, int loopCount = -1);
		void playNamedAnimationGroup(std::string_view name, int bodySection, int startFlag = 0, int loopCount = -1);
		void playSwitchedGroupForSection(AnimGroupID groupId, int bodySection, int startFlag, int loopCount, const AnimationGroup* previousGroup);
		bool setSourceKeyframes(KeyframeDefinition* kfData, int sourceIndex, bool isBiped);
		void makeInPlace(NI::Sequence* sequence);
		bool linkAnimationSequenceToBones(NI::Sequence** sequences, int sourceIndex);
		void updateMovementDelta(float timing, NI::Point3* inout_startingPosition, bool dontUpdatePositionDelta);

		//
		// Custom functions.
		//

		void deactivateSources();
		void reactivateSources();
		void resyncSectionSources(AnimGroupID restartGroup = AnimGroupID::NONE);

		bool applyTargetGroup(const TargetAnimGroup& targetGroup);
		bool getVanillaTarget(AnimGroupID groupId, TargetAnimGroup& out_target);
		bool hasNamedGroup(std::string_view name);
		void mergeAnimGroup(AnimationGroup* animGroup, int sourceIndex);
		int getAnimGroupSource(AnimGroupID groupId) const;
		AnimationGroup* getAnimGroup(AnimGroupID groupId) const;
		void clearAnimGroup(AnimGroupID groupId);
		void destroySourceSequences(int sourceIndex);
		std::string getSequenceName(int sourceIndex, int bodySection) const;
		bool setOverrideSourceKeyframes(KeyframeDefinition* animData);
		void onSectionInheritAnim(int bodySection);
		void swapAnimationGroups(AnimGroupID animationGroup1, AnimGroupID animationGroup2);

		bool hasOverrideAnimations() const;

		void revertSwitchedGroup(const TemporarySwitchedGroup& tsg);
		void revertTemporarySwitches(int bodySection);
		void setTemporarySwitch(TargetAnimGroup& target, int bodySection);

		bool addCustomAnim(KeyframeDefinition* kfData);
		bool applyCustomAnim(std::string_view name);
		bool removeCustomAnim(std::string_view name);
		void removeCustomAnimAtSource(int sourceIndex);
		bool removeAllCustomAnims();
		void resetCustomAnims();

		std::reference_wrapper<decltype(customSources)> getKeyframeSources();
		std::reference_wrapper<decltype(customAnimDefinitions)> getAnimationDefinitions();

		static void patch();
	};
}

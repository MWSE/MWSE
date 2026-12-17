#include "TES3ActorAnimationController.h"
#include "TES3AnimationData.h"
#include "TES3DataHandler.h"
#include "TES3Util.h"

#include "NINode.h"
#include "NIKeyframeManager.h"

#include "LuaManager.h"
#include "MemoryUtil.h"
#include "StringUtil.h"

#include "LuaAnimationTriggerEvent.h"
#include "LuaPlayAnimationGroupEvent.h"

namespace TES3 {
	constexpr int VanillaSourceCount = 3;
	constexpr int BaseAnimSourceIndex = 2;
	constexpr int OverrideSourceIndex = 0;
	constexpr int BodySectionCount = 3;

	// Engine sign-extends animGroupSourceIndices, limiting usable indices to 0..127.
	constexpr int MaxSourceCount = 128;

	// Engine reads 255 as -1 for "no source".
	constexpr int NoAnimGroupSourceIndex = 255;
	constexpr float fixedPointSpeedScale = 256.0f;

	//
	// TES3::AnimationDataVanilla
	//

	NI::Sequence* AnimationDataVanilla::SequenceGroup::at(int section) {
		return (&lower)[section];
	}

	const auto TES3_AnimationData_ctor = reinterpret_cast<void(__thiscall*)(AnimationDataVanilla*)>(0x46B7A0);
	AnimationDataVanilla* AnimationDataVanilla::ctor() {
		// Call original function.
		TES3_AnimationData_ctor(this);

		// Initialize custom data.
		patchedCastSpeed = (unsigned short)(1 * fixedPointSpeedScale);

		return this;
	}

	const auto TES3_AnimationData_playAnimationGroupForSection = reinterpret_cast<void(__thiscall*)(AnimationDataVanilla*, AnimGroupID, int, int, int)>(0x470AE0);
	void AnimationDataVanilla::playAnimationGroupForSection(AnimGroupID animationGroup, int bodySection, int startFlag, int loopCount) {
		if (!triggerPlayAnimationGroupEvent(animationGroup, bodySection, startFlag, loopCount)) {
			return;
		}

		playAnimationGroupForSectionVanilla(animationGroup, bodySection, startFlag, loopCount);
	}

	bool AnimationDataVanilla::triggerPlayAnimationGroupEvent(AnimGroupID& animationGroup, int bodySection, int& startFlag, int& loopCount) {
		if (mwse::lua::event::PlayAnimationGroupEvent::getEventEnabled()) {
			const auto stateHandle = mwse::lua::LuaManager::getInstance().getThreadSafeStateHandle();
			sol::object response = stateHandle.triggerEvent(new mwse::lua::event::PlayAnimationGroupEvent(reinterpret_cast<AnimationData*>(this), int(animationGroup), bodySection, startFlag, loopCount));
			if (response.get_type() == sol::type::table) {
				sol::table eventData = response;

				// Allow event blocking.
				if (eventData.get_or("block", false)) {
					return false;
				}

				// Allow overrides.
				animationGroup = eventData.get_or("group", animationGroup);
				startFlag = eventData.get_or("flags", startFlag);
				loopCount = eventData.get_or("loopCount", loopCount);
			}
		}

		return true;
	}

	void AnimationDataVanilla::playAnimationGroupForSectionVanilla(AnimGroupID animationGroup, int bodySection, int startFlag, int loopCount) {
		TES3_AnimationData_playAnimationGroupForSection(this, animationGroup, bodySection, startFlag, loopCount);
	}

	const auto TES3_AnimationData_setHeadNode = reinterpret_cast<void(__thiscall*)(AnimationDataVanilla*, NI::Node*)>(0x4704B0);
	void AnimationDataVanilla::setHeadNode(NI::Node* head) {
		TES3_AnimationData_setHeadNode(this, head);
	}

	const auto TES3_AnimationData_updateMovementDelta = reinterpret_cast<bool(__thiscall*)(AnimationDataVanilla*, float, NI::Point3*, bool)>(0x470320);
	void AnimationDataVanilla::updateMovementDelta(float timing, NI::Point3* inout_startingPosition, bool dontUpdatePositionDelta) {
		TES3_AnimationData_updateMovementDelta(this, timing, inout_startingPosition, dontUpdatePositionDelta);
	}

	void AnimationData::updateMovementDelta(float timing, NI::Point3* inout_startingPosition, bool dontUpdatePositionDelta) {
		AnimationDataVanilla::updateMovementDelta(timing, inout_startingPosition, dontUpdatePositionDelta);
	}

	const auto TES3_AnimationData_headTracking = reinterpret_cast<void(__thiscall*)(AnimationDataVanilla*, Reference*, Reference*)>(0x46F910);
	void AnimationDataVanilla::headTracking(Reference* actorRefr, Reference* targetRefr) {
		TES3_AnimationData_headTracking(this, actorRefr, targetRefr);
	}

	Reference* AnimationDataVanilla::getReference() const {
		if (actorNode) {
			return actorNode->getTes3Reference(false);
		}
		return nullptr;
	}

	void AnimationDataVanilla::playAnimationGroup(AnimGroupID animationGroup, int startFlag, int loopCount) {
		playAnimationGroupForSection(animationGroup, 0, startFlag, loopCount);
		playAnimationGroupForSection(animationGroup, 1, startFlag, loopCount);
		playAnimationGroupForSection(animationGroup, 2, startFlag, loopCount);
	}

	void AnimationDataVanilla::cancelAnimationLoop(bool jumpToLoopEnd) {
		// Cancel looping.
		for (int i = 0; i < BodySectionCount; ++i) {
			if (currentAnimGroups[i] != TES3::AnimGroupID::Idle) {
				loopCounts[i] = 0;
			}
		}

		if (jumpToLoopEnd) {
			// Advance the lower section animation directly to the end of the loop.
			const auto lowerGroup = currentAnimGroups[0];
			if (lowerGroup <= AnimGroupID::Last && animationGroups[int(lowerGroup)] &&
				AnimationGroup::getActionClass(lowerGroup) == AnimGroupActionClass::Looping) {
				auto loopEndTiming = animationGroups[int(lowerGroup)]->actionTimings[AnimationGroup::ActionIndex::Looping_LoopEnd];

				// Only move timing forward. Apply to all sections with the same animation as the lower section.
				if (timings[0] < loopEndTiming) {
					for (int i = 0; i < BodySectionCount; ++i) {
						if (currentAnimGroups[i] == lowerGroup) {
							setTiming(lowerGroup, i, loopEndTiming);
						}
					}
				}
			}
		}
	}

	void AnimationDataVanilla::setTiming(AnimGroupID groupId, int bodySection, float t) {
		// Update timing.
		timings[bodySection] = t;

		// Update index of next soundgen event.
		const std::span soundGens{ animGroupSoundGens[int(groupId)], animGroupSoundGenCounts[int(groupId)] };
		const auto nextSoundGen = std::ranges::find_if(soundGens, [t](const auto key) { return t <= key->startTime; });
		currentSoundGenIndices[bodySection] = int(nextSoundGen - soundGens.begin());
	}

	void AnimationDataVanilla::setCurrentTiming(int bodySection, float t) {
		auto groupId = currentAnimGroups[bodySection];
		if (int(groupId) <= int(AnimGroupID::Last)) {
			setTiming(groupId, bodySection, t);
		}
		else {
			timings[bodySection] = t;
			currentSoundGenIndices[bodySection] = 0;
		}
	}

	void AnimationData::swapAnimationGroups(AnimGroupID animationGroup1, AnimGroupID animationGroup2) {
		// Swap all animation group specific data.
		int g1 = int(animationGroup1), g2 = int(animationGroup2);
		std::swap(animationGroups[g1], animationGroups[g2]);
		std::swap(animGroupSourceIndices[g1], animGroupSourceIndices[g2]);
		std::swap(animGroupSoundGens[g1], animGroupSoundGens[g2]);
		std::swap(animGroupSoundGenCounts[g1], animGroupSoundGenCounts[g2]);
		std::swap(approxRootTravelSpeeds[g1], approxRootTravelSpeeds[g2]);

		// Fix up timing and sequence activation if the swap affects the currently playing animation.
		for (int i = 0; i < BodySectionCount; ++i) {
			auto group = int(currentAnimGroups[i]);

			if (group == g1 || group == g2) {
				// Ensure correct sequence is activated.
				int prevSource = currentAnimGroupSources[i], newSource = getAnimGroupSource(AnimGroupID(group));
				if (prevSource != newSource) {
					if (prevSource != -1) {
						auto prevSeq = customSources[prevSource].at(i);
						if (prevSeq) {
							manager->deactivateSequence(prevSeq);
						}
					}
					if (newSource != -1) {
						auto newSeq = customSources[newSource].at(i);
						if (newSeq) {
							manager->activateSequence(newSeq);
						}
					}
					currentAnimGroupSources[i] = newSource;
				}

				// Reset timing to the start of the current action. A swapped-in slot may be empty.
				if (animationGroups[group]) {
					float t = animationGroups[group]->actionTimings[currentActionIndices[i]];
					setTiming(AnimGroupID(group), i, t);
				}
			}
		}

		// Fix up movement root if the swap affects the currently playing animation.
		auto lowerGroup = currentAnimGroups[0];
		if (lowerGroup == animationGroup1 || lowerGroup == animationGroup2) {
			NI::Point3 unused;
			updateMovementDelta(timings[0], &unused, true);
		}
	}

	float AnimationDataVanilla::getCastSpeed() const {
		return patchedCastSpeed / fixedPointSpeedScale;
	}

	void AnimationDataVanilla::setCastSpeed(float speed) {
		speed = std::max(0.0f, std::min(255.0f, speed));
		patchedCastSpeed = (unsigned short)(speed * fixedPointSpeedScale);

		// Update current animation speed if currently casting.
		if (currentAnimGroups[1] == AnimGroupID::SpellCast) {
			// Ensure non-zero weaponSpeed to bypass the actor controller resetting the value on zero.
			weaponSpeed = speed + std::numeric_limits<float>::min();
		}
	}

	std::reference_wrapper<decltype(AnimationDataVanilla::currentAnimGroups)> AnimationDataVanilla::getCurrentAnimGroups() {
		return std::ref(currentAnimGroups);
	}

	std::reference_wrapper<decltype(AnimationDataVanilla::currentActionIndices)> AnimationDataVanilla::getCurrentActionIndices() {
		return std::ref(currentActionIndices);
	}

	std::reference_wrapper<decltype(AnimationDataVanilla::loopCounts)> AnimationDataVanilla::getLoopCounts() {
		return std::ref(loopCounts);
	}

	AnimationDataVanilla::TimingView::iterator AnimationDataVanilla::TimingView::begin() const {
		return animationData->timings;
	}

	AnimationDataVanilla::TimingView::iterator AnimationDataVanilla::TimingView::end() const {
		return animationData->timings + 3;
	}

	size_t AnimationDataVanilla::TimingView::size() const {
		return 3;
	}

	AnimationDataVanilla::TimingView AnimationDataVanilla::getTimings() {
		return { this };
	}

	std::reference_wrapper<decltype(AnimationDataVanilla::animationGroups)> AnimationDataVanilla::getAnimationGroups() {
		return std::ref(animationGroups);
	}

	std::reference_wrapper<decltype(AnimationDataVanilla::currentAnimGroupSources)> AnimationDataVanilla::getCurrentAnimGroupSources() {
		return std::ref(currentAnimGroupSources);
	}

	std::reference_wrapper<decltype(AnimationDataVanilla::animGroupSourceIndices)> AnimationDataVanilla::getAnimGroupSourceIndices() {
		return std::ref(animGroupSourceIndices);
	}

	std::reference_wrapper<decltype(AnimationDataVanilla::approxRootTravelSpeeds)> AnimationDataVanilla::getApproxRootTravelSpeeds() {
		return std::ref(approxRootTravelSpeeds);
	}

	std::reference_wrapper<decltype(AnimationDataVanilla::currentSoundGenIndices)> AnimationDataVanilla::getCurrentSoundGenIndices() {
		return std::ref(currentSoundGenIndices);
	}

	std::reference_wrapper<decltype(AnimationDataVanilla::animGroupSoundGenCounts)> AnimationDataVanilla::getAnimGroupSoundGenCounts() {
		return std::ref(animGroupSoundGenCounts);
	}

	std::reference_wrapper<decltype(AnimationDataVanilla::animGroupSoundGens)> AnimationDataVanilla::getAnimGroupSoundGens() {
		return std::ref(animGroupSoundGens);
	}

	//
	// TES3::AnimationData
	//

	AnimationData* AnimationData::ctor() {
		// Call base class ctor.
		AnimationDataVanilla::ctor();

		// Finish construction of new members.
		::new (&customSources) decltype(customSources);
		::new (&customAnimDefinitions) decltype(customAnimDefinitions);
		::new (&namedGroups) decltype(namedGroups);
		::new (&temporarySwitchedGroups) decltype(temporarySwitchedGroups);

		// Ensure there are 3 initial sources to match vanilla.
		// customSources elements are zeroed by the SequenceGroup ctor.
		customSources.resize(VanillaSourceCount);
		customAnimDefinitions.resize(VanillaSourceCount);
		std::fill(customAnimDefinitions.begin(), customAnimDefinitions.end(), nullptr);

		ownsOverrideAnimDefinition = false;

		// Set vanilla sequence pointers to some obvious junk data to catch accesses.
		memset(keyframeSources, 0xCD, sizeof(keyframeSources));

		return this;
	}

	const auto TES3_AnimationData_makeInPlace = reinterpret_cast<void(__thiscall*)(AnimationData*, NI::Sequence*)>(0x46BD50);
	void AnimationData::makeInPlace(NI::Sequence* sequence) {
		TES3_AnimationData_makeInPlace(this, sequence);
	}

	const auto TES3_AnimationData_linkAnimationSequenceToBones = reinterpret_cast<bool(__thiscall*)(AnimationData*, NI::Sequence**, int)>(0x46BB50);
	bool AnimationData::linkAnimationSequenceToBones(NI::Sequence** sequences, int sourceIndex) {
		// Split a clone so a failed split does not destroy the shared definition's sequence.
		const auto original = sequences[0];
		const auto copy = original && !sequences[1] ? original->clone() : nullptr;
		if (!copy) {
			return TES3_AnimationData_linkAnimationSequenceToBones(this, sequences, sourceIndex);
		}

		sequences[0] = copy;
		if (TES3_AnimationData_linkAnimationSequenceToBones(this, sequences, sourceIndex)) {
			original->release();
			return true;
		}

		sequences[0] = original;
		return false;
	}

	const auto TES3_AnimationData_dtor = reinterpret_cast<void(__thiscall*)(AnimationData*)>(0x46B830);
	const auto NI_Sequence_deleting_dtor = reinterpret_cast<void(__thiscall*)(NI::Sequence*, char)>(0x4F05E0);

	void AnimationData::dtor() {
		// Clean up all sequences.
		if (manager) {
			manager->deactivateAll();
			manager->removeAll();
		}
		for (auto& source : customSources) {
			for (int section = 0; section < BodySectionCount; ++section) {
				auto seq = source.at(section);
				if (seq) {
					NI_Sequence_deleting_dtor(seq, 1);
				}
			}
		}

		// Release loaded animations. Leave vanilla animations, which the actor owns.
		auto modelLoader = DataHandler::get()->nonDynamicData->meshData;
		if (ownsOverrideAnimDefinition) {
			modelLoader->releaseKeyframes(customAnimDefinitions[OverrideSourceIndex]);
		}
		for (int i = VanillaSourceCount; i < int(customAnimDefinitions.size()); ++i) {
			if (customAnimDefinitions[i]) {
				modelLoader->releaseKeyframes(customAnimDefinitions[i]);
			}
		}
		
		// Destruction of new members.
		temporarySwitchedGroups.~vector();
		namedGroups.~unordered_map();
		customAnimDefinitions.~vector();
		customSources.~vector();

		// Set vanilla sequence pointers to zero before dtor.
		memset(keyframeSources, 0, sizeof(keyframeSources));

		// Call base dtor.
		TES3_AnimationData_dtor(this);
	}

	bool AnimationData::setSourceKeyframes(KeyframeDefinition* kfData, int sourceIndex, bool isBiped) {
		if (sourceIndex < 0 || sourceIndex >= MaxSourceCount) {
			return false;
		}

		if (size_t(sourceIndex) >= customAnimDefinitions.size()) {
			// Allocate space for the new source.
			customAnimDefinitions.resize(sourceIndex + 1);
			customSources.resize(sourceIndex + 1);
		}

		auto& source = customSources[sourceIndex];
		if (actorNode == nullptr || kfData == nullptr || !kfData->hasLowerSequence() || source.lower) {
			return false;
		}

		// Store anim source before splitting so getSequenceName can read it.
		customAnimDefinitions[sourceIndex] = kfData;

		// Name clones after their destination source so NI::KeyframeManager entries never collide.
		const auto nameClone = [&](NI::Sequence* clone, int bodySection) {
			mwse::tes3::setDataString(&clone->name, (getSequenceName(sourceIndex, bodySection) + '$').c_str());
		};

		makeInPlace(kfData->sequences[0]);
		if (isBiped && actorNode->getObjectByName("Bip01")) {
			if (!linkAnimationSequenceToBones(kfData->sequences, sourceIndex)) {
				mwse::tes3::logAndShowError("%s animation keyframes do not belong to anim groups!\r\n", kfData->filename);
				customAnimDefinitions[sourceIndex] = nullptr;
				return false;
			}

			for (int bodySection = 0; bodySection < BodySectionCount; ++bodySection) {
				if (auto clone = source.at(bodySection)) {
					nameClone(clone, bodySection);
				}
			}
		}
		else {
			source.lower = kfData->sequences[0]->clone(true);
			if (sourceIndex >= VanillaSourceCount) {
				nameClone(source.lower, 0);
			}
		}

		if (isBiped) {
			// Check cloned sequences for bones that don't exist and remove them.
			for (int bodySection = 0; bodySection < BodySectionCount; ++bodySection) {
				auto seq = customSources[sourceIndex].at(bodySection);
				if (seq == nullptr) {
					continue;
				}

				// Re-implementation of remove_if on both arrays that handles TArray object lifetimes correctly.
				int removeIndex = 0;
				for (int i = 0; i < int(seq->objectNames.endIndex); ++i) {
					if (actorNode->getObjectByName(seq->objectNames[i])) {
						if (removeIndex < i) {
							std::swap(seq->objectNames.at(i), seq->objectNames.at(removeIndex));
							std::swap(seq->controllers.at(i), seq->controllers.at(removeIndex));
						}
						++removeIndex;
					}
				}
				for (int i = removeIndex; i < int(seq->objectNames.endIndex); ++i) {
					// mwse::log::getLog() << "[AnimLoader] Discarding unmatched bone '" << seq->objectNames.at(i) << "' from " << actorNode->getName() << std::endl;
					se::memory::_delete(seq->objectNames.at(i));
					seq->objectNames.at(i) = nullptr;
					seq->controllers.at(i) = nullptr;
				}
				seq->objectNames.endIndex = removeIndex;
				seq->controllers.endIndex = removeIndex;
			}
		}

		for (int bodySection = 0; bodySection < BodySectionCount; ++bodySection) {
			if (auto seq = source.at(bodySection)) {
				manager->addSequence(seq);
			}
		}
		return true;
	}

	void AnimationData::mergeAnimGroup(AnimationGroup* animGroup, int sourceIndex) {
		// Merge code for an individual group, based on the original implementation.
		auto groupId = animGroup->groupId;
		int i = int(groupId);

		// Start up idle animation if this is the base idle and there is no animation playing.
		if (currentAnimGroups[0] == AnimGroupID::NONE && nextAnimGroup == AnimGroupID::NONE && groupId == AnimGroupID::Idle) {
			nextAnimGroup = AnimGroupID::Idle;
		}

		// Set animation data, copying derived data from the animation group.
		// This is changed from vanilla, which did not cache these calculations.
		// AnimationGroup::calcNoteTimes and AnimationDataVanilla::calcRootMovement are now redundant.
		animationGroups[i] = animGroup;
		animGroupSourceIndices[i] = sourceIndex;
		approxRootTravelSpeeds[i] = animGroup->patchedRootTravelSpeed;

		// Clear existing soundgens.
		if (animGroupSoundGens[i]) {
			se::memory::_delete(animGroupSoundGens[i]);
		}
		animGroupSoundGens[i] = nullptr;

		// Derive new soundgen array from group.
		auto soundGenCount = animGroup->soundGenCount;
		animGroupSoundGenCounts[i] = soundGenCount;
		if (soundGenCount > 0) {
			auto soundGenArray = se::memory::_new<AnimationGroup::SoundGenKey*>(soundGenCount);
			for (unsigned int keyIndex = 0; keyIndex < soundGenCount; ++keyIndex) {
				soundGenArray[keyIndex] = animGroup->soundGenKeys + keyIndex;
			}
			animGroupSoundGens[i] = soundGenArray;
		}
	}

	bool AnimationData::setOverrideSourceKeyframes(KeyframeDefinition* kfData) {
		auto previousDefinition = customAnimDefinitions[OverrideSourceIndex];

		if (!setSourceKeyframes(kfData, OverrideSourceIndex, true)) {
			customAnimDefinitions[OverrideSourceIndex] = previousDefinition;
			return false;
		}

		// Retain the definition while this override source is installed.
		kfData->refCount++;
		ownsOverrideAnimDefinition = true;

		mergeAnimGroups(kfData->animationGroups, OverrideSourceIndex);
		return true;
	}

	int AnimationData::getAnimGroupSource(AnimGroupID groupId) const {
		int sourceIndex = animGroupSourceIndices[int(groupId)];
		return sourceIndex == NoAnimGroupSourceIndex ? -1 : sourceIndex;
	}

	AnimationGroup* AnimationData::getAnimGroup(AnimGroupID groupId) const {
		return groupId <= AnimGroupID::Last ? animationGroups[int(groupId)] : nullptr;
	}

	void AnimationData::clearAnimGroup(AnimGroupID groupId) {
		int i = int(groupId);

		animationGroups[i] = nullptr;
		animGroupSourceIndices[i] = NoAnimGroupSourceIndex;
		approxRootTravelSpeeds[i] = 0;

		if (animGroupSoundGens[i]) {
			se::memory::_delete(animGroupSoundGens[i]);
		}
		animGroupSoundGens[i] = nullptr;
		animGroupSoundGenCounts[i] = 0;

		for (int section = 0; section < BodySectionCount; ++section) {
			if (currentAnimGroups[section] == groupId) {
				currentAnimGroups[section] = AnimGroupID::NONE;
				currentAnimGroupSources[section] = -1;
			}
		}
	}

	void AnimationData::destroySourceSequences(int sourceIndex) {
		auto& source = customSources[sourceIndex];

		for (int section = 0; section < BodySectionCount; ++section) {
			auto seq = source.at(section);
			if (seq) {
				if (manager) {
					manager->deactivateSequence(seq);
					manager->removeSequence(seq);
				}
				NI_Sequence_deleting_dtor(seq, 1);
			}
		}

		for (int section = 0; section < BodySectionCount; ++section) {
			if (currentAnimGroupSources[section] == sourceIndex) {
				currentAnimGroupSources[section] = -1;
			}
		}

		source.lower = nullptr;
		source.upper = nullptr;
		source.leftArm = nullptr;
	}

	const auto TES3_animationSequenceNames = reinterpret_cast<const char**>(0x7889CC);

	std::string AnimationData::getSequenceName(int sourceIndex, int bodySection) const {
		if (sourceIndex < VanillaSourceCount) {
			return TES3_animationSequenceNames[sourceIndex * BodySectionCount + bodySection];
		}

		// Skip "Special Anim " to get the section name.
		const auto sectionName = TES3_animationSequenceNames[bodySection] + 0xD;
		return fmt::format("{} ({})", customAnimDefinitions.at(sourceIndex)->filename, sectionName);
	}

	void AnimationData::mergeAnimGroups(AnimationGroup* firstGroup, int sourceIndex) {
		for (auto iter = firstGroup; iter; iter = iter->nextGroup) {
			mergeAnimGroup(iter, sourceIndex);
		}
	}
	
	void AnimationData::setTemporarySwitch(TargetAnimGroup& target, int bodySection) {
		// This function switches in an animation group temporarily, which is reverted to the original when it is no longer being played.
		// The temporary switches are checked on every playGroup.
		// It is a compromise design which is easier than patching every animation group access and comparison.
		auto expireSwitch = temporarySwitchedGroups.end();

		for (auto t = temporarySwitchedGroups.begin(); t != temporarySwitchedGroups.end(); ++t) {
			if (t->temporary.group->groupId != target.group->groupId && t->activeSections[bodySection]) {
				// De-activate previous temporary anim group.
				t->activeSections[bodySection] = false;
				// Retire it if no section is using it.
				if (!(t->activeSections[0] || t->activeSections[1] || t->activeSections[2])) {
					expireSwitch = t;
				}
			}
		}
		if (expireSwitch != temporarySwitchedGroups.end()) {
			// The temporary anim group can be safely retired.
			revertSwitchedGroup(*expireSwitch);
			temporarySwitchedGroups.erase(expireSwitch);
		}

		// Look up any existing switch after erasing expired entries.
		TemporarySwitchedGroup* existingSwitch = nullptr;
		for (auto& t : temporarySwitchedGroups) {
			if (t.temporary.group->groupId == target.group->groupId) {
				// Re-use already-active matching temporary anim group.
				t.activeSections[bodySection] = true;
				existingSwitch = &t;
				break;
			}
		}

		if (!existingSwitch) {
			// Set up a new temporary anim group.
			int groupId = int(target.group->groupId);
			TemporarySwitchedGroup tsg{
				target,
				TargetAnimGroup{ animationGroups[groupId], getAnimGroupSource(target.group->groupId) },
				{ false, false, false }
			};
			tsg.activeSections[bodySection] = true;

			temporarySwitchedGroups.emplace_back(tsg);
			applyTargetGroup(tsg.temporary);
		}
		else {
			// There is a matching group id. Check if this is setting a different anim group with the same group id.
			if (target.group != existingSwitch->temporary.group) {
				// Replace the anim group without regard to the other body sections. A limitation of this design.
				existingSwitch->temporary = target;
				applyTargetGroup(target);
			}
		}
	}

	void AnimationData::revertTemporarySwitches(int bodySection) {
		// This function will flag a body section as not using a temporary anim group, then revert any switched groups not in use by any section.
		// It is a compromise design which is easier than patching every animation group access and comparison.
		auto expireSwitch = temporarySwitchedGroups.end();

		for (auto t = temporarySwitchedGroups.begin(); t != temporarySwitchedGroups.end(); ++t) {
			if (t->activeSections[bodySection]) {
				// De-activate previous temporary anim group.
				t->activeSections[bodySection] = false;
				// Retire it if no section is using it.
				if (!(t->activeSections[0] || t->activeSections[1] || t->activeSections[2])) {
					expireSwitch = t;
				}
				break;
			}
		}
		if (expireSwitch != temporarySwitchedGroups.end()) {
			// The temporary anim group can be safely retired.
			revertSwitchedGroup(*expireSwitch);
			temporarySwitchedGroups.erase(expireSwitch);
		}
	}

	void AnimationData::revertSwitchedGroup(const TemporarySwitchedGroup& tsg) {
		// Restore the original group when a switch expires.
		if (tsg.original.group) {
			// There is an original source that can be applied.
			applyTargetGroup(tsg.original);
		}
		else {
			// There was no original group present, and the current animation may need to be reset to idle.
			deactivateSources();
			clearAnimGroup(tsg.temporary.group->groupId);
			reactivateSources();
		}
	}

	void AnimationData::playAnimationGroup(AnimGroupID animationGroup, int startFlag, int loopCount) {
		// Route through the derived section wrapper so that temporary switches are reverted.
		playAnimationGroupForSection(animationGroup, 0, startFlag, loopCount);
		playAnimationGroupForSection(animationGroup, 1, startFlag, loopCount);
		playAnimationGroupForSection(animationGroup, 2, startFlag, loopCount);
	}

	void AnimationData::playAnimationGroupForSection(AnimGroupID groupId, int bodySection, int startFlag, int loopCount) {
		// Prevent out-of-bounds array access.
		if (bodySection < 0 || bodySection > 2) {
			return;
		}

		if (!triggerPlayAnimationGroupEvent(groupId, bodySection, startFlag, loopCount)) {
			return;
		}

		// Cancel any active temporary animation only after the event allows the play.
		const auto previousGroup = getAnimGroup(groupId);
		revertTemporarySwitches(bodySection);

		playSwitchedGroupForSection(groupId, bodySection, startFlag, loopCount, previousGroup);
	}

	void AnimationData::playNamedAnimationGroup(std::string_view name, int bodySection, int startFlag, int loopCount) {
		// Prevent out-of-bounds array access.
		if (bodySection < 0 || bodySection > 2) {
			return;
		}

		const auto canonicalName = KeyframeDefinition::toCanonicalName(name);
		auto iter = namedGroups.find(canonicalName);
		if (iter == namedGroups.end()) {
			return;
		}
		const auto namedGroupId = iter->second.group->groupId;
		auto groupId = namedGroupId;

		if (!triggerPlayAnimationGroupEvent(groupId, bodySection, startFlag, loopCount)) {
			return;
		}

		// Play redirected group directly without installing a named switch.
		if (groupId != namedGroupId) {
			const auto previousGroup = getAnimGroup(groupId);
			revertTemporarySwitches(bodySection);
			playSwitchedGroupForSection(groupId, bodySection, startFlag, loopCount, previousGroup);
			return;
		}

		// The event can mutate animation data, so resolve the named target again afterwards.
		iter = namedGroups.find(canonicalName);
		if (iter == namedGroups.end()) {
			return;
		}

		groupId = iter->second.group->groupId;
		const auto previousGroup = getAnimGroup(groupId);
		setTemporarySwitch(iter->second, bodySection);

		playSwitchedGroupForSection(groupId, bodySection, startFlag, loopCount, previousGroup);
	}

	// Force an immediate restart when a switch replaced the group in a slot this section is already playing.
	void AnimationData::playSwitchedGroupForSection(AnimGroupID groupId, int bodySection, int startFlag, int loopCount, const AnimationGroup* previousGroup) {
		const bool isImmediate = startFlag != 0;
		if (isImmediate && currentAnimGroups[bodySection] == groupId && getAnimGroup(groupId) != previousGroup) {
			currentAnimGroups[bodySection] = AnimGroupID::Idle;
		}

		playAnimationGroupForSectionVanilla(groupId, bodySection, startFlag, loopCount);
	}

	void AnimationData::deactivateSources() {
		// Disable sequences from current active sources.
		for (int i = 0; i < BodySectionCount; ++i) {
			auto currentSectionSource = currentAnimGroupSources[i];
			if (currentSectionSource != -1) {
				auto seq = customSources[currentSectionSource].at(i);
				if (seq) {
					manager->deactivateSequence(seq);
				}
			}
		}
	}

	void AnimationData::reactivateSources() {
		// Enable sequences for newly updated sources.
		for (int i = 0; i < BodySectionCount; ++i) {
			auto currentSectionSource = currentAnimGroupSources[i];
			if (currentSectionSource != -1) {
				auto seq = customSources[currentSectionSource].at(i);
				if (seq) {
					manager->activateSequence(seq);
				}
			}
		}

		// Update movement root so that the actor isn't shifted on the animation change.
		NI::Point3 unused;
		updateMovementDelta(timings[0], &unused, true);
	}

	// Resync playing sections to their group's source and restart timings. Call while deactivated.
	void AnimationData::resyncSectionSources(AnimGroupID restartGroup) {
		for (int i = 0; i < BodySectionCount; ++i) {
			auto groupId = currentAnimGroups[i];
			if (groupId > AnimGroupID::Last || animationGroups[int(groupId)] == nullptr) {
				continue;
			}

			const int sourceIndex = getAnimGroupSource(groupId);
			if (currentAnimGroupSources[i] != sourceIndex || groupId == restartGroup) {
				currentAnimGroupSources[i] = sourceIndex;
				float t = animationGroups[int(groupId)]->actionTimings[currentActionIndices[i]];
				setTiming(groupId, i, t);
			}
		}
	}

	bool AnimationData::applyTargetGroup(const TargetAnimGroup& targetGroup) {
		const auto targetId = targetGroup.group->groupId;
		const bool groupChanged = animationGroups[int(targetId)] != targetGroup.group;

		// Merge in group.
		deactivateSources();
		mergeAnimGroup(targetGroup.group, targetGroup.sourceIndex);

		// Restart sections playing a replaced group even if the source index did not change.
		resyncSectionSources(groupChanged ? targetId : AnimGroupID::NONE);
		reactivateSources();

		return true;
	}

	bool AnimationData::hasNamedGroup(std::string_view name) {
		return namedGroups.contains(KeyframeDefinition::toCanonicalName(name));
	}

	void AnimationData::onSectionInheritAnim(int bodySection) {
		// Called when an upper or left arm section's animation ends. It will inherit the current lower body animation.
		currentActionIndices[bodySection] = currentActionIndices[0];
		currentAnimGroups[bodySection] = currentAnimGroups[0];
		loopCounts[bodySection] = loopCounts[0];
		timings[bodySection] = timings[0];

		// Do necessary updates if the source has changed.
		int prevSource = currentAnimGroupSources[bodySection], newSource = currentAnimGroupSources[0];
		if (newSource != prevSource) {
			if (prevSource != -1) {
				auto prevSeq = customSources[prevSource].at(bodySection);
				if (prevSeq) {
					manager->deactivateSequence(prevSeq);
				}
			}
			if (newSource != -1) {
				auto newSeq = customSources[newSource].at(bodySection);
				if (newSeq) {
					manager->activateSequence(newSeq);
				}
			}
			currentAnimGroupSources[bodySection] = newSource;
		}
	}

	bool AnimationData::hasOverrideAnimations() const {
		return customSources[0].lower != nullptr;
	}

	bool AnimationData::getVanillaTarget(AnimGroupID groupId, TargetAnimGroup& out_target) {
		// Find a vanilla anim group using the original priority of sources.
		for (int v = 0; v < VanillaSourceCount; ++v) {
			auto vanillaAnim = customAnimDefinitions[v];
			if (vanillaAnim) {
				auto vanillaGroup = vanillaAnim->animationGroups->findGroup(groupId);
				if (vanillaGroup) {
					out_target.group = vanillaGroup;
					out_target.sourceIndex = v;
					return true;
				}
			}
		}
		return false;
	}

	bool AnimationData::addCustomAnim(KeyframeDefinition* kfData) {
		if (std::find(customAnimDefinitions.cbegin(), customAnimDefinitions.cend(), kfData) != customAnimDefinitions.cend()) {
			return false;
		}

		// Reuse a freed custom slot so existing source indices stay stable.
		auto freeSlot = std::find(customAnimDefinitions.begin() + VanillaSourceCount, customAnimDefinitions.end(), nullptr);
		const int sourceIndex = freeSlot - customAnimDefinitions.begin();
		if (sourceIndex >= MaxSourceCount) {
			return false;
		}

		const bool isAppending = freeSlot == customAnimDefinitions.end();
		const bool isBiped = customSources[BaseAnimSourceIndex].upper != nullptr;
		if (!setSourceKeyframes(kfData, sourceIndex, isBiped)) {
			// Release the slot if setup failed.
			if (isAppending) {
				customAnimDefinitions.pop_back();
				customSources.pop_back();
			}
			else {
				customAnimDefinitions[sourceIndex] = nullptr;
			}
			return false;
		}
		kfData->refCount++;

		// Named anims are indexed separately, using namedGroups as a lookup table.
		for (auto& namedGroup : kfData->namedGroups) {
			namedGroups.emplace(namedGroup.first, TargetAnimGroup{ namedGroup.second, sourceIndex });
		}

		return true;
	}

	bool AnimationData::applyCustomAnim(std::string_view name) {
		auto iter = std::find_if(customAnimDefinitions.begin(), customAnimDefinitions.end(),
			[&](TES3::KeyframeDefinition* anim) { return anim && name == anim->filename; }
		);
		if (iter == customAnimDefinitions.end()) {
			return false;
		}
		int sourceIndex = iter - customAnimDefinitions.begin();
		auto kfData = *iter;

		// Merge in groups from this anim.
		deactivateSources();
		mergeAnimGroups(kfData->animationGroups, sourceIndex);
		resyncSectionSources();
		reactivateSources();

		return true;
	}

	bool AnimationData::removeCustomAnim(std::string_view name) {
		// Match custom sources case-insensitively to match the model loader cache.
		auto iter = std::find_if(customAnimDefinitions.begin() + VanillaSourceCount, customAnimDefinitions.end(),
			[&](TES3::KeyframeDefinition* anim) { return anim && se::string::iequal(name, anim->filename); }
		);
		if (iter == customAnimDefinitions.end()) {
			return false;
		}
		removeCustomAnimAtSource(iter - customAnimDefinitions.begin());
		return true;
	}

	void AnimationData::removeCustomAnimAtSource(int sourceIndex) {
		auto kfData = customAnimDefinitions[sourceIndex];

		deactivateSources();

		// Revert switched groups inline to avoid nesting deactivate/reactivate.
		for (auto& tsg : temporarySwitchedGroups) {
			if (tsg.original.sourceIndex == sourceIndex) {
				// Fall back to a vanilla group or clear the original target.
				if (!tsg.original.group || !getVanillaTarget(tsg.original.group->groupId, tsg.original)) {
					tsg.original = TargetAnimGroup{ nullptr, -1 };
				}
			}
			if (tsg.temporary.sourceIndex == sourceIndex) {
				if (tsg.original.group) {
					mergeAnimGroup(tsg.original.group, tsg.original.sourceIndex);
				}
				else {
					clearAnimGroup(tsg.temporary.group->groupId);
				}
			}
		}
		const auto matchTemporarySourceIndex = [&](const auto& tsg) {
			return tsg.temporary.sourceIndex == sourceIndex;
		};
		auto iterErase = std::remove_if(temporarySwitchedGroups.begin(), temporarySwitchedGroups.end(), matchTemporarySourceIndex);
		temporarySwitchedGroups.erase(iterErase, temporarySwitchedGroups.end());

		// Merge in vanilla groups to replace animgroups from this anim.
		for (int groupId = 0; groupId <= int(AnimGroupID::Last); ++groupId) {
			if (animGroupSourceIndices[groupId] == sourceIndex) {
				TargetAnimGroup vanillaTarget;
				if (getVanillaTarget(AnimGroupID(groupId), vanillaTarget)) {
					mergeAnimGroup(vanillaTarget.group, vanillaTarget.sourceIndex);
				}
				else {
					clearAnimGroup(AnimGroupID(groupId));
				}
			}
		}

		resyncSectionSources();
		destroySourceSequences(sourceIndex);
		reactivateSources();

		// Clear named groups owned by this source before releasing kfData.
		std::erase_if(namedGroups, [&](const auto& entry) { return entry.second.sourceIndex == sourceIndex; });

		customAnimDefinitions[sourceIndex] = nullptr;
		DataHandler::get()->nonDynamicData->meshData->releaseKeyframes(kfData);
	}

	bool AnimationData::removeAllCustomAnims() {
		bool removedAny = false;
		for (int sourceIndex = int(customAnimDefinitions.size()) - 1; sourceIndex >= VanillaSourceCount; --sourceIndex) {
			if (customAnimDefinitions[sourceIndex]) {
				removeCustomAnimAtSource(sourceIndex);
				removedAny = true;
			}
		}
		return removedAny;
	}

	void AnimationData::resetCustomAnims() {
		deactivateSources();
		temporarySwitchedGroups.clear();

		// Merge in vanilla animations in original priority order.
		for (int layer = BaseAnimSourceIndex; layer >= 0; --layer) {
			if (customAnimDefinitions[layer]) {
				mergeAnimGroups(customAnimDefinitions[layer]->animationGroups, layer);
			}
		}

		resyncSectionSources();
		reactivateSources();
	}

	// Return copies so Lua never holds pointers into customSources storage.
	sol::table AnimationData::getKeyframeSources_lua(sol::this_state ts) const {
		sol::state_view state = ts;
		sol::table result = state.create_table(static_cast<int>(customSources.size()), 0);
		for (size_t i = 0; i < customSources.size(); ++i) {
			result[i + 1] = customSources[i];
		}
		return result;
	}

	std::vector<KeyframeDefinition*> AnimationData::getAnimationDefinitions() const {
		return customAnimDefinitions;
	}

	//
	// Patch: Extended animation system.
	//

#if _DEBUG
	// Debug builds add another member to vectors, increasing the offset of the data pointer.
	static constexpr auto CUSTOM_SOURCES_OFFSET_C = offsetof(AnimationData, customSources) + 0x4;
#define CUSTOM_SOURCES_OFFSET 0x7E8
#else
	static constexpr auto CUSTOM_SOURCES_OFFSET_C = offsetof(AnimationData, customSources);
#define CUSTOM_SOURCES_OFFSET 0x7E4
#endif
	// The inline asm below cannot use CUSTOM_SOURCES_OFFSET_C directly. Guard against layout drift.
	static_assert(CUSTOM_SOURCES_OFFSET == CUSTOM_SOURCES_OFFSET_C, "CUSTOM_SOURCES_OFFSET does not match the layout of AnimationData::customSources.");

	__declspec(naked) NI::Sequence* addData_getLowerGroup() {
		__asm {
			mov edx, [esi + CUSTOM_SOURCES_OFFSET]	// edx = esi->customSources.begin
			lea eax, [edi + edi*2]
			mov eax, [edx + eax*4]	// eax = (edx + edi * sizeof(SequenceGroup))->lower
			ret
		}
	}
	__declspec(naked) void patchAddData() {
		__asm {
			test eax, eax
		}
	}
	const size_t patchAddData_size = 0x2;

	const BYTE patchLinkAnimSequences1[] = {
		0x74, 0x0B		// jmp short
	};
	const size_t patchLinkAnimSequences1_size = sizeof(patchLinkAnimSequences1);

	__declspec(naked) void patchLinkAnimSequences2() {
		__asm {
			add esp, 8
			mov edx, [esp + 0x40]		// mov edx, [esp+sourceIndex]
			lea ecx, [edx + edx*2]
			add ecx, edi				// ecx += sectionIndex
			mov edx, [esp + 0x24]		// mov edx, [esp+this]
			mov edx, [edx + CUSTOM_SOURCES_OFFSET]		// edx = edx->customSources.begin
			mov [edx + ecx*4], eax		// *sequence = eax
			jmp $ + 0x16				// jump to end of loop
		}
	}
	const size_t patchLinkAnimSequences2_size = 0x1E;

	__declspec(naked) NI::Sequence* update_getUpperSequence() {
		__asm {
			mov ecx, [ebp + CUSTOM_SOURCES_OFFSET]	// ecx = ebp->customSources.begin
			lea edx, [eax + eax*2 + 1]
			mov eax, [ecx + edx*4]	// eax = (ecx + eax * sizeof(SequenceGroup))->upper
			ret
		}
	}

	__declspec(naked) NI::Sequence* update_getLeftArmSequence() {
		__asm {
			mov ecx, [ebp + CUSTOM_SOURCES_OFFSET]	// ecx = ebp->customSources.begin
			lea edx, [eax + eax*2 + 2]
			mov eax, [ecx + edx*4]	// eax = (ecx + eax * sizeof(SequenceGroup))->leftArm
			ret
		}
	}

	__declspec(naked) NI::Sequence* setSequencePlayback_getSequence() {
		__asm {
			mov ecx, [esi + CUSTOM_SOURCES_OFFSET]	// ecx = esi->customSources.begin
			lea eax, [eax + eax*2]
			add eax, edi
			mov eax, [ecx + eax*4]	// eax = *(ecx + eax * sizeof(SequenceGroup) + edi * sizeof(NI::Sequence*))
			ret
		}
	}

	__declspec(naked) NI::Sequence* patchSetSequencePlayback_getSequence() {
		__asm {
			mov eax, ebp			// eax = sourceIndex
		}
	}
	const size_t patchSetSequencePlayback_getSequence_size = 2;

	__declspec(naked) NI::Sequence* setSequencePlayback_getUpperSequence() {
		__asm {
			mov ecx, [esi + CUSTOM_SOURCES_OFFSET]	// ecx = esi->customSources.begin
			lea edx, [eax + eax*2 + 1]
			mov eax, [ecx + edx*4]	// eax = (ecx + eax * sizeof(SequenceGroup))->upper
			ret
		}
	}

	__declspec(naked) NI::Sequence* setSequencePlayback_getLeftArmSequence() {
		__asm {
			mov ecx, [esi + CUSTOM_SOURCES_OFFSET]	// ecx = esi->customSources.begin
			lea edx, [eax + eax*2 + 2]
			mov eax, [ecx + edx*4]	// eax = (ecx + eax * sizeof(SequenceGroup))->leftArm
			ret
		}
	}

	__declspec(naked) NI::Sequence* setAnimationStateDirect_getSequence() {
		__asm {
			mov ecx, [esi + CUSTOM_SOURCES_OFFSET]	// ecx = esi->customSources.begin
			lea eax, [eax + eax*2]
			add eax, edi
			mov eax, [ecx + eax*4]	// eax = *(ecx + eax * sizeof(SequenceGroup) + edi * sizeof(NI::Sequence*))
			ret
		}
	}

	__declspec(naked) NI::Sequence* patchSetAnimationStateDirect() {
		__asm {
			mov eax, ebx			// eax = sourceIndex
			nop
		}
	}
	const size_t patchSetAnimationStateDirect_size = 3;

	const auto NI_Sequence_ctor = reinterpret_cast<NI::Sequence* (__thiscall*)(NI::Sequence*, const char*, unsigned int, unsigned int)>(0x70F470);
	NI::Sequence* __fastcall splitBodySectionSequences_newSequence(AnimationData* _this, DWORD _EDX_, NI::Sequence* seq, int bodySection, int sourceIndex) {
		return NI_Sequence_ctor(seq, _this->getSequenceName(sourceIndex, bodySection).c_str(), 1, 1);
	}

	__declspec(naked) NI::Sequence* patchSplitBodySectionSequences() {
		__asm {
			push ecx				// push sourceIndex
			push edx				// push bodySection
			push eax				// push new sequence
			mov ecx, [esp + 0x30]	// set up thiscall
			jmp $ + 0xC				// jmp to call
		}
	}
	const size_t patchSplitBodySectionSequences_size = 0xC;

	__declspec(naked) void patchOnSectionInheritAnim() {
		__asm {
			push esi				// push bodySection
			mov ecx, ebp			// set up thiscall
		}
	}
	const size_t patchOnSectionInheritAnim_size = 0x3;

	//
	// Patch: Lua events from animations. Dependent on new TES3::AnimationGroup parser.
	//

	bool __fastcall animUpdateSoundEvents_checkEvent(AnimationGroup::SoundGenKey* key, Reference* reference, bool flagExecuteEvent) {
		if (!flagExecuteEvent || key->sound == nullptr) {
			return false;
		}

		const auto e = key->getLuaEvent();
		if (e) {
			// This is really a "LuaEvent:" key. Signal an event.
			if (mwse::lua::event::AnimationTriggerEvent::getEventEnabled()) {
				auto stateHandle = mwse::lua::LuaManager::getInstance().getThreadSafeStateHandle();
				stateHandle.triggerEvent(new mwse::lua::event::AnimationTriggerEvent(reference, e->id, e->param));
			}
			// Don't try to play this as a sound.
			return false;
		}

		// It's a regular sound.
		return flagExecuteEvent;
	}

	__declspec(naked) void patchAnimUpdateSoundEvents() {
		__asm {
			mov edx, [esp + 0x24]	// edx = reference
			push [esp + 0x28]		// push stack var flagPlaySound
			call $					// replace with call target
			test al, al
			jz $ + 0x35F			// skip sound if false

			xor bl, bl				// rearranged code of next block
			_emit 0x3B				// masm bug workaround. used instead of cmp esi, [0x7C86D8]
			_emit 0x35
			_emit 0xD8
			_emit 0x86
			_emit 0x7C
			_emit 0
		}
	}
	const size_t patchAnimUpdateSoundEvents_size = 0x1D;

	//
	// Patch: Parser call in vanilla KeyframeDefinition::ctor
	//
	
	__declspec(naked) void patchKeyframeDefinitionCallParser() {
		__asm {
			push ebx		// push KeyframeDefinition
		}
	}
	const size_t patchKeyframeDefinitionCallParser_size = 1;

	//
	// Patch: Allow changing cast animation speed. Custom speed is read and applied on initial cast.
	//

	static_assert(int(AnimGroupID::SwimWalkForward) == 0x2B);
	static_assert(int(AnimGroupID::Jump2w) == 0x7F);
	static_assert(int(AnimGroupID::SpellCast) == 0x80);
	static_assert(int(AnimGroupID::Attack1) == 0x83);
	static_assert(int(AnimGroupID::WeaponTwoWide) == 0x8F);
	static_assert(offsetof(AnimationDataVanilla, deltaTime) == 0x64);
	static_assert(offsetof(AnimationDataVanilla, movementSpeed) == 0x4D8);
	static_assert(offsetof(AnimationDataVanilla, weaponSpeed) == 0x4DC);

#pragma warning(push)
#pragma warning(disable: 4102)
	__declspec(naked) bool patchApplyAnimationSpeed() {
		__asm {
			fld [ebp + 0x64]		// ebp->AnimationData.deltaTime

		isMovementAnim:
			cmp cl, 0x2B			// AnimGroup_SwimWalkForward
			jb isWeaponAnim
			cmp cl, 0x7F			// AnimGroup_Jump2w
			ja isWeaponAnim
		movement:
			fmul [ebp + 0x4D8]		// * ebp->AnimationData.movementSpeed
			jmp done

		isWeaponAnim:
			cmp cl, 0x80			// AnimGroup_SpellCast (added test)
			je weapon
			cmp cl, 0x83			// AnimGroup_Attack1 (added creature and h2h attacks)
			jb done
			cmp cl, 0x8F			// AnimGroup_WeaponTwoWide
			ja done
		weapon:
			fmul [ebp + 0x4DC]		// * ebp->AnimationData.weaponSpeed
			nop
			nop
			nop
		done:
		}
	}
	const size_t patchApplyAnimationSpeed_size = 0x2D;
#pragma warning(pop)

	void __fastcall setAnimSpeedOnCast(TES3::AnimationData* animData) {
		// Ensure non-zero weaponSpeed to bypass the actor controller resetting the value on zero.
		animData->weaponSpeed = animData->getCastSpeed() + std::numeric_limits<float>::min();
	}

	float __fastcall updateWorldDataBeforeScale(TES3::Reference* reference) {
		// Match vanilla calcRootMovement pre-scale update condition.
		const auto animData = reference->getAttachedAnimationData();
		if (animData && animData->movementRootNode && animData->manager) {
			reference->sceneNode->update();
		}
		return reference->getScale();
	}

	void AnimationData::patch() {
		using se::memory::genCallEnforced;
		using se::memory::genCallUnprotected;
		using se::memory::genNOPUnprotected;
		using se::memory::writeByteUnprotected;
		using se::memory::writeBytesUnprotected;
		using se::memory::writeDoubleWordUnprotected;
		using se::memory::writePatchCodeUnprotected;

		// Override AnimationData creation with MWSE extended struct.
		auto AnimationDataExtended_ctor = &AnimationData::ctor;
		writeDoubleWordUnprotected(0x4E6386 + 1, sizeof(AnimationData));
		genCallEnforced(0x4E63A5, 0x46B7A0, *reinterpret_cast<DWORD*>(&AnimationDataExtended_ctor));
		writeDoubleWordUnprotected(0x4E64C7 + 1, sizeof(AnimationData));
		genCallEnforced(0x4E64E6, 0x46B7A0, *reinterpret_cast<DWORD*>(&AnimationDataExtended_ctor));
		writeDoubleWordUnprotected(0x4E6747 + 1, sizeof(AnimationData));
		genCallEnforced(0x4E6766, 0x46B7A0, *reinterpret_cast<DWORD*>(&AnimationDataExtended_ctor));
		writeDoubleWordUnprotected(0x4E69CD + 1, sizeof(AnimationData));
		genCallEnforced(0x4E69EC, 0x46B7A0, *reinterpret_cast<DWORD*>(&AnimationDataExtended_ctor));
		writeDoubleWordUnprotected(0x4E6C42 + 1, sizeof(AnimationData));
		genCallEnforced(0x4E6C5F, 0x46B7A0, *reinterpret_cast<DWORD*>(&AnimationDataExtended_ctor));

		auto AnimationDataExtended_dtor = &AnimationData::dtor;
		genCallEnforced(0x4E46E7, 0x46B830, *reinterpret_cast<DWORD*>(&AnimationDataExtended_dtor));
		genCallEnforced(0x4E4C88, 0x46B830, *reinterpret_cast<DWORD*>(&AnimationDataExtended_dtor));
		genCallEnforced(0x4E6852, 0x46B830, *reinterpret_cast<DWORD*>(&AnimationDataExtended_dtor));
		genCallEnforced(0x4E6E03, 0x46B830, *reinterpret_cast<DWORD*>(&AnimationDataExtended_dtor));
		genCallEnforced(0x4E893D, 0x46B830, *reinterpret_cast<DWORD*>(&AnimationDataExtended_dtor));

		// Override KeyframeDefinition creation with MWSE extended struct.
		static_assert(sizeof(KeyframeDefinition) < 0x80, "KeyframeDefinition is too big for the engine's one-byte allocation size.");
		auto KeyframeDefinitionExtended_ctor = &KeyframeDefinition::ctor;
		writeByteUnprotected(0x4EE24F + 1, sizeof(KeyframeDefinition));
		genCallEnforced(0x4EE26D, 0x4EDBF0, *reinterpret_cast<DWORD*>(&KeyframeDefinitionExtended_ctor));
		// Override parser call in KeyframeDefinition ctor.
		writePatchCodeUnprotected(0x4EDC87, reinterpret_cast<BYTE*>(&patchKeyframeDefinitionCallParser), patchKeyframeDefinitionCallParser_size);

		// Override KeyframeDefinition destruction to clean up extended members.
		auto KeyframeDefinitionExtended_dtor = &KeyframeDefinition::dtor;
		genCallEnforced(0x4F021F, 0x4EDCD0, *reinterpret_cast<DWORD*>(&KeyframeDefinitionExtended_dtor)); // AnimatedObject::dtor
		genCallEnforced(0x4F05AD, 0x4EDCD0, *reinterpret_cast<DWORD*>(&KeyframeDefinitionExtended_dtor)); // AnimatedObject::loadModel
		// The remaining engine teardown paths inline the vanilla dtor logic instead of calling it.
		// Redirect their final delete of the keyframe definition to also clean up extended members.
		const auto KeyframeDefinition_deleteAfterInlinedDtor = reinterpret_cast<DWORD>(&KeyframeDefinition::deleteAfterInlinedDtor);
		genCallEnforced(0x4EE550, 0x727530, KeyframeDefinition_deleteAfterInlinedDtor); // ModelLoader::releaseByFilePath
		genCallEnforced(0x4EE800, 0x727530, KeyframeDefinition_deleteAfterInlinedDtor); // ModelLoader::releaseKeyframes
		genCallEnforced(0x4F03B5, 0x727530, KeyframeDefinition_deleteAfterInlinedDtor); // AnimatedObject::freeAnimData
		genCallEnforced(0x4F04EB, 0x727530, KeyframeDefinition_deleteAfterInlinedDtor); // AnimatedObject::loadModel
		genCallEnforced(0x4F073D, 0x727530, KeyframeDefinition_deleteAfterInlinedDtor); // AnimatedObject::reloadBaseModel
		genCallEnforced(0x4F0A3F, 0x727530, KeyframeDefinition_deleteAfterInlinedDtor); // AnimatedObject::releaseClone
		genCallEnforced(0x4F0B88, 0x727530, KeyframeDefinition_deleteAfterInlinedDtor); // AnimatedObject::replaceVisualNode

		// Extend AnimationGroup dtor to clean up memory.
		auto AnimationGroup_dtor = &AnimationGroup::dtor;
		genCallEnforced(0x492863, 0x492880, *reinterpret_cast<DWORD*>(&AnimationGroup_dtor));

		// Patch: Allow changing cast animation speed. Custom speed is read and applied on initial cast.
		writePatchCodeUnprotected(0x46CAC0, reinterpret_cast<BYTE*>(&patchApplyAnimationSpeed), patchApplyAnimationSpeed_size);
		genCallUnprotected(0x541B81, reinterpret_cast<DWORD>(&setAnimSpeedOnCast), 0xA);

		// Replace text key to animation group parser.
		genCallEnforced(0x4EDC8A, 0x4C30F0, reinterpret_cast<DWORD>(&KeyframeDefinition::parseSeqTextKeysToAnimGroups));

		// Disable "Animation group note problem" warning triggered by testing custom notes.
		if constexpr (DEBUG_ANIM_PARSER) {
			writeByteUnprotected(0x4C3A71, 0xEB);
		}

		// Patch every mergeAnimGroups call.
		auto AnimationDataExtended_mergeAnimGroups = &AnimationData::mergeAnimGroups;
		genCallEnforced(0x4E646C, 0x4708D0, *reinterpret_cast<DWORD*>(&AnimationDataExtended_mergeAnimGroups));
		genCallEnforced(0x4E6485, 0x4708D0, *reinterpret_cast<DWORD*>(&AnimationDataExtended_mergeAnimGroups));
		genCallEnforced(0x4E6574, 0x4708D0, *reinterpret_cast<DWORD*>(&AnimationDataExtended_mergeAnimGroups));
		genCallEnforced(0x4E6827, 0x4708D0, *reinterpret_cast<DWORD*>(&AnimationDataExtended_mergeAnimGroups));
		genCallEnforced(0x4E68B5, 0x4708D0, *reinterpret_cast<DWORD*>(&AnimationDataExtended_mergeAnimGroups));
		genCallEnforced(0x4E695A, 0x4708D0, *reinterpret_cast<DWORD*>(&AnimationDataExtended_mergeAnimGroups));
		genCallEnforced(0x4E6AC5, 0x4708D0, *reinterpret_cast<DWORD*>(&AnimationDataExtended_mergeAnimGroups));
		genCallEnforced(0x4E6B6A, 0x4708D0, *reinterpret_cast<DWORD*>(&AnimationDataExtended_mergeAnimGroups));
		genCallEnforced(0x4E6BBF, 0x4708D0, *reinterpret_cast<DWORD*>(&AnimationDataExtended_mergeAnimGroups));
		genCallEnforced(0x4E6BD8, 0x4708D0, *reinterpret_cast<DWORD*>(&AnimationDataExtended_mergeAnimGroups));
		genCallEnforced(0x4E6CED, 0x4708D0, *reinterpret_cast<DWORD*>(&AnimationDataExtended_mergeAnimGroups));

		// Patch every setSourceKeyframes call.
		auto AnimationDataExtended_setSourceKeyframes = &AnimationData::setSourceKeyframes;
		genCallEnforced(0x46B9FA, 0x46BA30, *reinterpret_cast<DWORD*>(&AnimationDataExtended_setSourceKeyframes));
		genCallEnforced(0x4E644C, 0x46BA30, *reinterpret_cast<DWORD*>(&AnimationDataExtended_setSourceKeyframes));
		genCallEnforced(0x4E6808, 0x46BA30, *reinterpret_cast<DWORD*>(&AnimationDataExtended_setSourceKeyframes));
		genCallEnforced(0x4E68F7, 0x46BA30, *reinterpret_cast<DWORD*>(&AnimationDataExtended_setSourceKeyframes));
		genCallEnforced(0x4E699D, 0x46BA30, *reinterpret_cast<DWORD*>(&AnimationDataExtended_setSourceKeyframes));
		genCallEnforced(0x4E6AA7, 0x46BA30, *reinterpret_cast<DWORD*>(&AnimationDataExtended_setSourceKeyframes));
		genCallEnforced(0x4E6B05, 0x46BA30, *reinterpret_cast<DWORD*>(&AnimationDataExtended_setSourceKeyframes));
		genCallEnforced(0x4E6B4B, 0x46BA30, *reinterpret_cast<DWORD*>(&AnimationDataExtended_setSourceKeyframes));
		genCallEnforced(0x4E6BA0, 0x46BA30, *reinterpret_cast<DWORD*>(&AnimationDataExtended_setSourceKeyframes));

		// Patch every keyframeSources access.
		genCallUnprotected(0x46B979, reinterpret_cast<DWORD>(addData_getLowerGroup), 0x9);
		writePatchCodeUnprotected(0x46B982, reinterpret_cast<BYTE*>(patchAddData), patchAddData_size);

		writeBytesUnprotected(0x46BCF2, patchLinkAnimSequences1, patchLinkAnimSequences1_size);
		writePatchCodeUnprotected(0x46BCFC, reinterpret_cast<BYTE*>(patchLinkAnimSequences2), patchLinkAnimSequences2_size);

		genCallUnprotected(0x46CA17, reinterpret_cast<DWORD>(update_getUpperSequence), 0xA);
		genCallUnprotected(0x46CA33, reinterpret_cast<DWORD>(update_getLeftArmSequence), 0xA);
		genCallUnprotected(0x46E68A, reinterpret_cast<DWORD>(update_getUpperSequence), 0xA);
		genCallUnprotected(0x46E6B2, reinterpret_cast<DWORD>(update_getLeftArmSequence), 0xA);

		genCallUnprotected(0x470E22, reinterpret_cast<DWORD>(setSequencePlayback_getSequence), 0xB);
		genCallUnprotected(0x470E61, reinterpret_cast<DWORD>(setSequencePlayback_getSequence), 0xB);
		writePatchCodeUnprotected(0x470E7C, reinterpret_cast<BYTE*>(patchSetSequencePlayback_getSequence), patchSetSequencePlayback_getSequence_size);
		genCallUnprotected(0x470E7E, reinterpret_cast<DWORD>(setSequencePlayback_getSequence), 0x9);
		genCallUnprotected(0x4718F1, reinterpret_cast<DWORD>(setSequencePlayback_getUpperSequence), 0xA);
		writePatchCodeUnprotected(0x47190B, reinterpret_cast<BYTE*>(patchSetSequencePlayback_getSequence), patchSetSequencePlayback_getSequence_size);
		genCallUnprotected(0x47190D, reinterpret_cast<DWORD>(setSequencePlayback_getUpperSequence), 0x9);
		genCallUnprotected(0x471970, reinterpret_cast<DWORD>(setSequencePlayback_getLeftArmSequence), 0xA);
		writePatchCodeUnprotected(0x47198A, reinterpret_cast<BYTE*>(patchSetSequencePlayback_getSequence), patchSetSequencePlayback_getSequence_size);
		genCallUnprotected(0x47198C, reinterpret_cast<DWORD>(setSequencePlayback_getLeftArmSequence), 0x9);

		genCallUnprotected(0x471A84, reinterpret_cast<DWORD>(setAnimationStateDirect_getSequence), 0xB);
		writePatchCodeUnprotected(0x471A9F, reinterpret_cast<BYTE*>(patchSetAnimationStateDirect), patchSetAnimationStateDirect_size);
		genCallUnprotected(0x471AA2, reinterpret_cast<DWORD>(setAnimationStateDirect_getSequence), 0x8);

		// Pre-scale world data update previously performed inside calcRootMovement.
		genCallUnprotected(0x4E8331, reinterpret_cast<DWORD>(&updateWorldDataBeforeScale), 0x6);

		// Patch sequence cloning to avoid out of bounds read + SequenceManager requires unique sequence names.
		writePatchCodeUnprotected(0x46BBC6, reinterpret_cast<BYTE*>(patchSplitBodySectionSequences), patchSplitBodySectionSequences_size);
		genCallUnprotected(0x46BBD9, reinterpret_cast<DWORD>(splitBodySectionSequences_newSequence));

		// Patch source management after an animation ends, where upper and left arm sections inherit the lower section animation.
		auto AnimationDataExtended_onSectionInheritAnim = &AnimationData::onSectionInheritAnim;
		writePatchCodeUnprotected(0x46DA12, reinterpret_cast<BYTE*>(&patchOnSectionInheritAnim), patchOnSectionInheritAnim_size);
		genCallUnprotected(0x46DA15, *reinterpret_cast<DWORD*>(&AnimationDataExtended_onSectionInheritAnim), 0x12);
		writePatchCodeUnprotected(0x46E639, reinterpret_cast<BYTE*>(&patchOnSectionInheritAnim), patchOnSectionInheritAnim_size);
		genCallUnprotected(0x46E63C, *reinterpret_cast<DWORD*>(&AnimationDataExtended_onSectionInheritAnim), 0x12);

		// Patch animation sound events to also trigger lua events.
		writePatchCodeUnprotected(0x46F553, reinterpret_cast<BYTE*>(&patchAnimUpdateSoundEvents), patchAnimUpdateSoundEvents_size);
		genCallUnprotected(0x46F553 + 0x8, reinterpret_cast<DWORD>(animUpdateSoundEvents_checkEvent));
	}

}

#include "TES3AnimationGroup.h"

#include "TES3Creature.h"
#include "TES3DataHandler.h"
#include "TES3Sound.h"

#include "NIKeyframeManager.h"

#include "LuaManager.h"
#include "LuaKeyframesParsedEvent.h"

#include "StringUtil.h"
#include "MemoryUtil.h"

#include "Log.h"

namespace TES3 {
	/// <summary>
	/// AnimationGroup
	/// </summary>

	const auto TES3_AnimationGroup_ctor = reinterpret_cast<AnimationGroup * (__thiscall*)(AnimationGroup*, int)>(0x4927F0);
	AnimationGroup* AnimationGroup::ctor(int animGroupId) {
		TES3_AnimationGroup_ctor(this, animGroupId);

		// Extra setup for the new anim parser.
		patchedRootTravelSpeed = 0;
		if (actionCount > 0) {
			actionTimings = se::memory::_new<float>(actionCount);
			memset(actionTimings, 0, sizeof(float) * actionCount);
		}

		return this;
	}

	const auto TES3_AnimationGroup_dtor = reinterpret_cast<void(__thiscall*)(AnimationGroup*)>(0x492880);
	void AnimationGroup::dtor() {
		// Clear cached Lua userdata because the vanilla destructor never reaches BaseObject::dtor.
		clearCachedLuaObject(this);

		// Clean up lua events.
		for (auto& key : getSoundGenKeys()) {
			if (key.hasLuaEvent()) {
				key.freeLuaEvent();
			}
		}

		TES3_AnimationGroup_dtor(this);
	}

	const auto TES3_AnimationGroup_setSoundGenCount = reinterpret_cast<void(__thiscall*)(AnimationGroup*, unsigned int)>(0x492980);
	void AnimationGroup::setSoundGenCount(unsigned int newCount) {
		TES3_AnimationGroup_setSoundGenCount(this, newCount);
	}

	const auto TES3_AnimationGroup_setSoundGenVolume = reinterpret_cast<void(__thiscall*)(AnimationGroup*, unsigned int, float)>(0x492B20);
	void AnimationGroup::setSoundGenVolume(unsigned int index, float volume) {
		TES3_AnimationGroup_setSoundGenVolume(this, index, volume);
	}

	const auto TES3_AnimationGroup_setSoundGenPitch = reinterpret_cast<void(__thiscall*)(AnimationGroup*, unsigned int, float)>(0x492B50);
	void AnimationGroup::setSoundGenPitch(unsigned int index, float pitch) {
		TES3_AnimationGroup_setSoundGenPitch(this, index, pitch);
	}

	AnimationGroup* AnimationGroup::findGroup(AnimGroupID id) {
		for (auto iter = this; iter; iter = iter->nextGroup) {
			if (iter->groupId == id) {
				return iter;
			}
		}
		return nullptr;
	}

	const auto TES3_data_animGroupActionClasses = reinterpret_cast<int*>(0x78B0A8);
	AnimGroupActionClass AnimationGroup::getActionClass(AnimGroupID id) {
		int actionClass = TES3_data_animGroupActionClasses[int(id)];
		return AnimGroupActionClass(actionClass);
	}

	std::span<int> AnimationGroup::getActionFrames() {
		return { actionFrames, actionCount };
	}

	std::span<float> AnimationGroup::getActionTimings() {
		return { actionTimings, actionCount };
	}

	std::span<AnimationGroup::SoundGenKey> AnimationGroup::getSoundGenKeys() {
		return { soundGenKeys, soundGenCount };
	}

	AnimationGroup::LuaEvent::LuaEvent(const std::string_view& _id, const std::string_view& _param) :
		refCount(0),
		id(_id),
		param(_param)
	{

	}

	AnimationGroup::LuaEvent::~LuaEvent() {
		if constexpr (DEBUG_ANIM_PARSER) {
			mwse::log::getLog() << fmt::format("[AnimParser] Cleaning up lua event. ID: '{}'; Param: '{}'\n", id, param);
		}
	}

	std::string AnimationGroup::LuaEvent::toString() const {
		return fmt::format("{} {}", id, param);
	}

	static_assert(alignof(Sound) > AnimationGroup::SoundGenKey::luaEventMark);
	static_assert(alignof(AnimationGroup::LuaEvent) > AnimationGroup::SoundGenKey::luaEventMark);

	bool AnimationGroup::SoundGenKey::hasLuaEvent() const {
		return (reinterpret_cast<uintptr_t>(sound) & luaEventMark) != 0;
	}

	void AnimationGroup::SoundGenKey::freeLuaEvent() {
		// A regular sound belongs to the engine.
		const auto event = getLuaEvent();
		if (event == nullptr) {
			return;
		}

		event->refCount--;
		if (event->refCount == 0) {
			delete event;
		}
		sound = nullptr;
	}

	Sound* AnimationGroup::SoundGenKey::getSound() const {
		if (hasLuaEvent()) {
			return nullptr;
		}
		return sound;
	}

	void AnimationGroup::SoundGenKey::setSound(Sound* sound) {
		// Release any Lua event before replacing the key's pointer.
		freeLuaEvent();
		this->sound = sound;
	}

	AnimationGroup::LuaEvent* AnimationGroup::SoundGenKey::getLuaEvent() const {
		if (!hasLuaEvent()) {
			return nullptr;
		}
		return reinterpret_cast<LuaEvent*>(reinterpret_cast<uintptr_t>(sound) & ~luaEventMark);
	}

	void AnimationGroup::SoundGenKey::setLuaEvent(LuaEvent* e) {
		if (e == getLuaEvent()) {
			return;
		}

		// Release any Lua event before replacing the key's pointer.
		freeLuaEvent();
		if (e) {
			e->refCount++;
			sound = reinterpret_cast<Sound*>(reinterpret_cast<uintptr_t>(e) | luaEventMark);
		}
	}

	std::string AnimationGroup::SoundGenKey::toString() const {
		if (const auto event = getLuaEvent()) {
			return fmt::format("LuaEvent {}", event->toString());
		}
		if (const auto soundObject = getSound()) {
			return soundObject->id;
		}
		return "(null)";
	}

	/// <summary>
	/// KeyframeDefinition
	/// </summary>

	const auto TES3_KeyframeDefinitionVanilla_ctor = reinterpret_cast<KeyframeDefinitionVanilla * (__thiscall*)(KeyframeDefinitionVanilla*, const char*, const char*)>(0x4EDBF0);
	KeyframeDefinition* KeyframeDefinition::ctor(const char* nifPath, const char* name) {
		// Construct new members first, because they are used during parsing in the base constructor.
		::new (&namedGroups) decltype(namedGroups);

		// Call base class ctor.
		TES3_KeyframeDefinitionVanilla_ctor(this, nifPath, name);
		return this;
	}

	const auto TES3_KeyframeDefinitionVanilla_dtor = reinterpret_cast<void (__thiscall*)(KeyframeDefinitionVanilla*)>(0x4EDCD0);
	void KeyframeDefinition::dtor() {
		// Clean up new members.
		destroyNamedGroups();

		// Call base class dtor.
		TES3_KeyframeDefinitionVanilla_dtor(this);
	}

	void KeyframeDefinition::destroyNamedGroups() {
		// Named groups are not part of the animationGroups chain, which the base dtor frees.
		for (auto& [name, group] : namedGroups) {
			group->dtor();
			se::memory::_delete(group);
		}
		namedGroups.~decltype(namedGroups)();
	}

	void KeyframeDefinition::destroyUncached() {
		// Failed loads are never cached and keep refCount 0, so vanilla releaseKeyframes cannot free them.
		dtor();
		se::memory::_delete(this);
	}

	void __cdecl KeyframeDefinition::deleteAfterInlinedDtor(KeyframeDefinition* kfData) {
		// Replaces the final delete on engine teardown paths that inline the vanilla dtor logic
		// instead of calling it. Only the extended members still need cleaning up here.
		kfData->destroyNamedGroups();
		se::memory::_delete(kfData);
	}

	/// <summary>
	/// Animation text key parser.
	/// </summary>

	// Replicate Morrowind's 15 fps action timing. Used for testing only.
	int timeToFrameNumber(float time) {
		return std::lrint(15.0f * time);
	}

	float frameNumberToTime(int frame) {
		return frame / 15.0f;
	}

	struct TextKeyParser {
		using string = std::string;
		using string_view = std::string_view;
		using ActionIndex = AnimationGroup::ActionIndex;

		KeyframeDefinition* kfData;
		AnimationGroup* firstGroup;
		AnimationGroup* lastGroup;
		std::vector<AnimationGroup*> activeAnimGroups;
		std::vector<AnimationGroup*> expireGroups;
		std::optional<Creature*> matchedCreature;

		TextKeyParser(KeyframeDefinition* _kfData) : kfData(_kfData), firstGroup(nullptr), lastGroup(nullptr) {}

		int parse(NI::Sequence* sequence, const char* meshPath);
		Creature* getMatchedCreature();
		void parseNoteAction(float time, std::string_view noteKey, std::string_view noteValue);
		void parseNoteSound(float time, std::string_view noteKey, std::string_view noteValue);
		void parseNoteLuaEvent(float time, std::string_view noteKey, std::string_view noteValue);
		float measureRootMovementSpeedOverLoop(NI::TimeController* rootController, AnimationGroup* animGroup);
		void testResult(NI::Sequence* sequence, const char* meshPath);

		static const std::unordered_map<string, AnimGroupID>& getAnimationNameMap();
	};

	const auto TES3_soundGenGenericNames = reinterpret_cast<const char**>(0x7B064C);
	const auto TES3_soundGenGenericNamesEnd = TES3_soundGenGenericNames + 8;
	const auto TES3_animGroupNames = reinterpret_cast<const char**>(0x78A970);

	constexpr int MaxGroupActions = 39;
	const auto TES3_animGroupActionIds = reinterpret_cast<const int(*)[MaxGroupActions]>(0x78B300);

	constexpr int ActionClassCount = int(AnimGroupActionClass::MeleeWeapon) + 1;
	const auto TES3_animActionTextByActionClass = reinterpret_cast<const char* const(*)[ActionClassCount]>(0x78ABC8);

	int TextKeyParser::parse(NI::Sequence* sequence, const char* meshPath) {
		// Currently active animations.
		// Animation notes can overlap multiple anims, but only for action classes 0-2.
		AnimationGroup* lastAnimGroup = nullptr;
		if constexpr (DEBUG_ANIM_PARSER) {
			mwse::log::getLog() << "[AnimParser] Parsing kf text keys for " << meshPath << std::endl;
		}

		std::vector<ParsedTextKeyEntry> entries;

		for (auto& key : sequence->textKeys->getKeys()) {
			if (!key.text) {
				continue;
			}

			// Go through and collect each key.
			const char* p = key.text;
			while (*p != '\0') {
				// Trim newlines.
				while (*p == '\r' || *p == '\n') { ++p; }

				// Search for end of note. Trim trailing spaces.
				const char* noteBegin = p;
				while (*p != '\0' && *p != '\r' && *p != '\n') { ++p; }
				const char* noteEnd = p;
				while (noteEnd != noteBegin && noteEnd[-1] == ' ') { --noteEnd; }
				string_view note{ noteBegin, (size_t)std::distance(noteBegin, noteEnd) };

				// Split note into key and value.
				auto splitAt = std::find(note.begin(), note.end(), ':');
				if (splitAt != note.end()) {
					auto valueBegin = splitAt + 1;
					while (valueBegin != note.end() && *valueBegin == ' ') { ++valueBegin; }

					std::string noteKey{ noteBegin, (size_t)std::distance(note.begin(), splitAt) };
					std::string noteValue{ valueBegin, note.end() };

					entries.push_back({ key.time, std::move(noteKey), std::move(noteValue) });
				}

				// Skip to next newline.
				while (*p != '\0' && *p != '\n') { ++p; }
			}
		}

		// Fire off events to let people modify the entries.
		using mwse::lua::LuaManager;
		using mwse::lua::event::KeyframesParsedEvent;
		if (KeyframesParsedEvent::getEventEnabled()) {
			const auto stateHandle = LuaManager::getInstance().getThreadSafeStateHandle();
			sol::object response = stateHandle.triggerEvent(new KeyframesParsedEvent(meshPath, entries));
			if (response.get_type() == sol::type::table) {
				sol::table eventData = response;
				sol::optional<sol::table> luaEntries = eventData["textKeys"];
				if (luaEntries) {
					KeyframesParsedEvent::refillEntryVector(luaEntries.value(), entries);
				}
			}
		}

		std::optional<float> previousTextKey;
		for (const auto& entry : entries) {
			// Remove expiring groups when the timestamp advances, before processing the new entry.
			// Expiry is deferred until then so that all other notes sharing the end key's timestamp still apply.
			if (previousTextKey && previousTextKey.value() != entry.time) {
				const auto inExpiredGroups = [&](const AnimationGroup* g) {
					return std::find(expireGroups.begin(), expireGroups.end(), g) != expireGroups.end();
				};
				auto iterErase = std::remove_if(activeAnimGroups.begin(), activeAnimGroups.end(), inExpiredGroups);
				activeAnimGroups.erase(iterErase, activeAnimGroups.end());
				expireGroups.clear();
			}
			previousTextKey = entry.time;

			// Dispatch based on key name.
			if (se::string::iequal(entry.key, "Sound") || se::string::iequal(entry.key, "SoundGen")) {
				parseNoteSound(entry.time, entry.key, entry.value);
			}
			else if (se::string::iequal(entry.key, "LuaEvent")) {
				parseNoteLuaEvent(entry.time, entry.key, entry.value);
			}
			else {
				parseNoteAction(entry.time, entry.key, entry.value);
			}
		}

		// Calculate root movement and count groups.
		auto rootController = sequence->getController("Bip01");
		if (rootController == nullptr) {
			rootController = sequence->getController("Root Bone");
		}

		int groupCount = kfData->namedGroups.size();
		for (auto g = firstGroup; g; g = g->nextGroup) {
			++groupCount;

			if (rootController != nullptr) {
				auto actionClass = AnimationGroup::getActionClass(g->groupId);
				if (actionClass == AnimGroupActionClass::Looping) {
					// Root movement measurement is over a loop cycle.
					auto travelSpeed = measureRootMovementSpeedOverLoop(rootController, g);
					g->patchedRootTravelSpeed = short(std::lrint(travelSpeed));
				}
			}
		}

		// Write to output pointer before finishing.
		kfData->animationGroups = firstGroup;
		return groupCount;
	}

	Creature* TextKeyParser::getMatchedCreature() {
		if (matchedCreature.has_value()) {
			return matchedCreature.value();
		}

		// Find the creature for generic SoundGen notes by matching the mesh path.
		auto records = DataHandler::get()->nonDynamicData;
		matchedCreature = nullptr;
		for (auto object : *records->list) {
			if (object->objectType != ObjectType::Creature) {
				continue;
			}

			const auto creatureMeshPath = object->getModelPath();
			if (creatureMeshPath && _stricmp(creatureMeshPath, kfData->filename) == 0) {
				matchedCreature = static_cast<Creature*>(object);
				break;
			}
		}
		return matchedCreature.value();
	}

	void TextKeyParser::parseNoteAction(float time, std::string_view noteKey, std::string_view noteValue) {
		// Check for animation name. Vanilla animations are indexed by an id, while all others are by string.
		string lowercaseName = se::string::to_lower_copy(noteKey);
		bool isNamedAnim = false;
		AnimGroupID matchedGroupId = AnimGroupID::Idle9;
		AnimationGroup* newGroup = nullptr;

		const auto& animationNames = getAnimationNameMap();
		auto iterAnimName = animationNames.find(lowercaseName);
		if (iterAnimName != animationNames.end()) {
			// Vanilla name.
			matchedGroupId = iterAnimName->second;
		}
		else {
			// Non-vanilla, treat as named animation.
			isNamedAnim = true;
			auto itt = kfData->namedGroups.find(lowercaseName);
			if constexpr (DEBUG_ANIM_PARSER) {
				mwse::log::getLog() << "[AnimParser] Named animation: '" << noteKey << "'" << std::endl;
			}

			// A behave-as-group-id is required to get the correct action class.
			if (itt != kfData->namedGroups.end()) {
				matchedGroupId = itt->second->groupId;
			}
			else if (se::string::istarts_with(noteValue, "AsGroup ")) {
				// Check for behave-as-group assignment key. Named anims without AsGroup default to Idle9, set above.
				string asGroup = se::string::to_lower_copy(noteValue.substr(8));
				iterAnimName = animationNames.find(asGroup);
				matchedGroupId = (iterAnimName != animationNames.end()) ? iterAnimName->second : AnimGroupID::Idle9;
				if constexpr (DEBUG_ANIM_PARSER) {
					mwse::log::getLog() << "[AnimParser] '" << lowercaseName << "' AsGroup '" << asGroup << "' = " << int(matchedGroupId) << std::endl;
				}

				// Clear all active anims.
				activeAnimGroups.clear();

				// Construct new anim group.
				newGroup = se::memory::_new<AnimationGroup>();
				newGroup->ctor(int(matchedGroupId));
				activeAnimGroups.emplace_back(newGroup);
			}
		}

		auto actionClass = AnimationGroup::getActionClass(matchedGroupId);

		for (int actionIndex : TES3_animGroupActionIds[int(matchedGroupId)]) {
			if (actionIndex == -1) {
				break;
			}
			auto actionText = TES3_animActionTextByActionClass[actionIndex][int(actionClass)];

			// Note this is a prefix match. e.g. actionText could be "Stop."
			if (se::string::istarts_with(noteValue, actionText)) {
				// Resolve existing group by name or vanilla chain, not shared AsGroup id, then mark active.
				AnimationGroup* animGroup = newGroup;
				if (animGroup == nullptr) {
					if (isNamedAnim) {
						auto itt = kfData->namedGroups.find(lowercaseName);
						if (itt != kfData->namedGroups.end()) {
							animGroup = itt->second;
						}
					}
					else {
						for (auto g = firstGroup; g; g = g->nextGroup) {
							if (g->groupId == matchedGroupId) {
								animGroup = g;
								break;
							}
						}
					}

					if (animGroup && std::find(activeAnimGroups.begin(), activeAnimGroups.end(), animGroup) == activeAnimGroups.end()) {
						activeAnimGroups.emplace_back(animGroup);
					}
				}

				if (animGroup == nullptr) {
					// Sound notes can apply to multiple overlapping anims, but only for action classes 0-2.
					// On new anim group, clear all active non-overlapping action class anims.
					auto iterErase = std::remove_if(
						activeAnimGroups.begin(), activeAnimGroups.end(),
						[&](const AnimationGroup* g) {
							return AnimationGroup::getActionClass(g->groupId) > AnimGroupActionClass::CreatureAttack;
						}
					);
					activeAnimGroups.erase(iterErase, activeAnimGroups.end());

					// Construct new anim group.
					newGroup = se::memory::_new<AnimationGroup>();
					newGroup->ctor(int(matchedGroupId));
					activeAnimGroups.emplace_back(newGroup);
					animGroup = newGroup;
				}

				// Set action timing. The conditional is a safety check to avoid array overrun.
				if (actionIndex >= 0 && unsigned(actionIndex) < animGroup->actionCount) {
					animGroup->actionTimings[actionIndex] = time;
					animGroup->actionFrames[actionIndex] = timeToFrameNumber(time);

					// Propagate Start/End timing to missing Loop Start/Loop End timing.
					if (actionClass == AnimGroupActionClass::Looping) {
						if (actionIndex == ActionIndex::Looping_Start && animGroup->actionFrames[ActionIndex::Looping_LoopStart] == 0) {
							animGroup->actionTimings[ActionIndex::Looping_LoopStart] = animGroup->actionTimings[actionIndex];
							animGroup->actionFrames[ActionIndex::Looping_LoopStart] = animGroup->actionFrames[actionIndex];
						}
						else if (actionIndex == ActionIndex::Looping_End && animGroup->actionFrames[ActionIndex::Looping_LoopEnd] == 0) {
							animGroup->actionTimings[ActionIndex::Looping_LoopEnd] = animGroup->actionTimings[actionIndex];
							animGroup->actionFrames[ActionIndex::Looping_LoopEnd] = animGroup->actionFrames[actionIndex];
						}
					}
				}

				// Sound notes can apply to multiple overlapping anims, but only for action classes 0-2.
				// Remove them from the active list on their end actions.
				switch (actionClass) {
				case AnimGroupActionClass::NonLooping:
				case AnimGroupActionClass::Looping:
					if (actionIndex == ActionIndex::Looping_End) {
						expireGroups.emplace_back(animGroup);
					}
					break;
				case AnimGroupActionClass::CreatureAttack:
					if (actionIndex == ActionIndex::CreatureAttack_End) {
						expireGroups.emplace_back(animGroup);
					}
					break;
				}
				break;
			}
		}

		if (newGroup) {
			if (isNamedAnim) {
				kfData->namedGroups[lowercaseName] = newGroup;
			}
			else {
				// Append to anim group chain.
				if (lastGroup) {
					lastGroup->nextGroup = newGroup;
				}
				else {
					firstGroup = newGroup;
				}
				lastGroup = newGroup;
			}
		}
	}

	void TextKeyParser::parseNoteSound(float time, std::string_view noteKey, std::string_view noteValue) {
		auto records = DataHandler::get()->nonDynamicData;
		Sound* matchedSound = nullptr;
		std::optional<float> volumeParam, pitchParam;

		// Sounds and soundgens can have volume and pitch parameters.
		// Sound ids can have spaces in them, but spaces are also parameter separators.
		// The parser first checks for ',' and if it exists accepts spaces in the id, else falls back to ' '.
		auto separator1 = noteValue.find(',');
		if (separator1 == string_view::npos) {
			separator1 = noteValue.find(' ');
		}
		string_view soundId = noteValue.substr(0, separator1);

		if (separator1 != string_view::npos) {
			// Volume follows the first separator, pitch follows a second one. As in vanilla, a separator
			// with no value yields a parameter of 0. atof reads from the null-terminated source note.
			auto params = noteValue.substr(separator1 + 1);
			auto volumeBegin = std::min(params.find_first_not_of(' '), params.size());
			volumeParam = float(std::atof(params.data() + volumeBegin));

			auto separator2 = params.find(',', volumeBegin);
			if (separator2 == string_view::npos) {
				separator2 = params.find(' ', volumeBegin);
			}
			if (separator2 != string_view::npos) {
				pitchParam = float(std::atof(params.data() + separator2 + 1));
			}
		}

		if (se::string::iequal(noteKey, "SoundGen")) {
			// Convert soundgens to sounds based on creature.
			auto iterSoundGenName = std::find_if(
				TES3_soundGenGenericNames, TES3_soundGenGenericNamesEnd,
				[&](const char* x) { return se::string::iequal(soundId, x); }
			);
			if (iterSoundGenName != TES3_soundGenGenericNamesEnd && !activeAnimGroups.empty()) {
				int index = iterSoundGenName - TES3_soundGenGenericNames;
				matchedSound = records->getSoundGeneratorSound(getMatchedCreature(), index);
			}
		}
		else { // noteKey is "Sound"
			string id{ soundId };
			matchedSound = records->findSound(id.c_str());
		}

		if (matchedSound) {
			// Apply sound to active groups.
			for (auto animGroup : activeAnimGroups) {
				int newIndex = animGroup->soundGenCount;
				animGroup->setSoundGenCount(animGroup->soundGenCount + 1);
				auto soundGen = &animGroup->soundGenKeys[newIndex];

				soundGen->startTime = time;
				soundGen->startFrame = timeToFrameNumber(time);
				soundGen->sound = matchedSound;
				if (volumeParam) {
					animGroup->setSoundGenVolume(newIndex, volumeParam.value());
				}
				if (pitchParam) {
					animGroup->setSoundGenPitch(newIndex, pitchParam.value());
				}
			}
		}
	}

	void TextKeyParser::parseNoteLuaEvent(float time, std::string_view noteKey, std::string_view noteValue) {
		string_view eventParam;

		// Decode event name and parameter. The parameter is the first text after a space.
		auto separatorAt = noteValue.find(' ');
		string_view eventName = noteValue.substr(0, separatorAt);

		if (separatorAt != string_view::npos) {
			auto paramAt = noteValue.find_first_not_of(' ', separatorAt);
			if (paramAt != string_view::npos) {
				eventParam = noteValue.substr(paramAt);
			}
		}

		if (eventName.empty()) {
			return;
		}

		// Events are owned by the groups they are placed in. Without an active group the event would leak.
		if (activeAnimGroups.empty()) {
			return;
		}

		// Create new event data and place it in the soundgen array of active groups.
		if constexpr (DEBUG_ANIM_PARSER) {
			mwse::log::getLog() << "[AnimParser] LuaEvent name=" << eventName << " param=" << eventParam << std::endl;
		}
		const auto newEvent = new AnimationGroup::LuaEvent(eventName, eventParam);
		for (auto animGroup : activeAnimGroups) {
			int newIndex = animGroup->soundGenCount;
			animGroup->setSoundGenCount(animGroup->soundGenCount + 1);
			auto soundGen = &animGroup->soundGenKeys[newIndex];

			soundGen->startTime = time;
			soundGen->startFrame = timeToFrameNumber(time);
			soundGen->setLuaEvent(newEvent);
		}
	}

	float TextKeyParser::measureRootMovementSpeedOverLoop(NI::TimeController* rootController, AnimationGroup* animGroup) {
		float loopStartTime = animGroup->actionTimings[ActionIndex::Looping_LoopStart];
		float loopEndTime = animGroup->actionTimings[ActionIndex::Looping_LoopEnd];

		if (loopEndTime > loopStartTime) {
			// Invoke controller on temp node instead of activating the sequence.
			auto root = NI::Node::create();
			NI::ObjectNET* target = root;

			// Reset controller time state per sample so deltas over 1 s are not discarded,
			// and clamp so sampling the last key does not wrap around.
			const auto savedFlags = rootController->flags;
			const auto savedPhase = rootController->phase;
			const auto savedStartTime = rootController->startTime;
			const auto savedLastTime = rootController->lastTime;
			const auto savedLastScaledTime = rootController->lastScaledTime;
			const auto savedUpdateRequired = rootController->updateRequired;

			std::swap(rootController->target, target);
			rootController->setActive(true);
			rootController->setCycleType(NI::TimeControllerFlags::Clamp);
			rootController->phase = 0;

			auto sampleRootAtTime = [rootController, &root](float time) {
				rootController->startTime = time;
				rootController->lastTime = time;
				rootController->lastScaledTime = time;
				rootController->updateRequired = true;
				rootController->update(time);
				return root->localTranslate;
			};

			NI::Point3 startPoint = sampleRootAtTime(loopStartTime);
			NI::Point3 movement = sampleRootAtTime(loopEndTime) - startPoint;

			std::swap(rootController->target, target);
			rootController->flags = savedFlags;
			rootController->phase = savedPhase;
			rootController->startTime = savedStartTime;
			rootController->lastTime = savedLastTime;
			rootController->lastScaledTime = savedLastScaledTime;
			rootController->updateRequired = savedUpdateRequired;

			// Note that movement is measured in the XY plane.
			movement.z = 0;
			return movement.length() / (loopEndTime - loopStartTime);
		}
		return 0.0f;
	}

	const auto TES3_parseSeqTextKeysToAnimGroups = reinterpret_cast<int(__cdecl*)(NI::Sequence*, const char*, AnimationGroup**)>(0x4C30F0);
	void TextKeyParser::testResult(NI::Sequence* sequence, const char* meshPath) {
		// Compare to vanilla. Note that the vanilla parser will modify the text keys in-place.
		AnimationGroup* standardParseGroups = nullptr;
		int standardParseCount = TES3_parseSeqTextKeysToAnimGroups(sequence, meshPath, &standardParseGroups);

		// Compare total anim groups found.
		int newParseCount = 0;
		for (const AnimationGroup* agNew = kfData->animationGroups; agNew; agNew = agNew->nextGroup, ++newParseCount) {}
		mwse::log::getLog() << "[AnimParser] Testing anim=" << meshPath << std::endl;
		mwse::log::getLog() << "[AnimParser] Group count std=" << standardParseCount << " new=" << newParseCount << std::endl;

		const AnimationGroup* agStd = standardParseGroups;
		for (const AnimationGroup* agNew = kfData->animationGroups; agNew && agStd; agNew = agNew->nextGroup, agStd = agStd->nextGroup) {
			mwse::log::getLog() << "[AnimParser] Checking group=" << TES3_animGroupNames[int(agNew->groupId)] << std::endl;

			// Compare group id.
			if (agNew->groupId != agStd->groupId) {
				mwse::log::getLog() << "[AnimParser] TEST FAIL groupId std=" << TES3_animGroupNames[int(agStd->groupId)] << " new=" << TES3_animGroupNames[int(agNew->groupId)] << std::endl;
			}

			// Compare if actions match, using frame numbers. Action timing is a deferred calculation in vanilla.
			if (agNew->actionCount != agStd->actionCount) {
				mwse::log::getLog() << "[AnimParser] TEST FAIL actionCount std=" << int(agStd->actionCount) << " new=" << int(agNew->actionCount) << std::endl;
			}
			else {
				if (memcmp(agNew->actionFrames, agStd->actionFrames, agStd->actionCount * sizeof(agStd->actionFrames[0])) != 0) {
					mwse::log::getLog() << "[AnimParser] TEST FAIL actionFrames" << std::endl;
					for (unsigned int i = 0; i < agStd->actionCount; ++i) {
						mwse::log::getLog() << "[AnimParser]     act " << i << ": std=" << agStd->actionFrames[i] << " new=" << agNew->actionFrames[i] << std::endl;
					}
				}
			}

			// Compare sounds. Sound timing is a deferred calculation in vanilla.
			// Vanilla can have sound events past the end of the animation, so these are excluded from tests.
			unsigned int i, stdSoundGenCount = 0, newSoundGenCount = 0;
			if (agStd->actionCount > 0) {
				auto lastActionFrame = agStd->actionFrames[agStd->actionCount - 1];

				for (i = 0; i < agStd->soundGenCount; ++i) {
					if (agStd->soundGenKeys[i].startFrame <= lastActionFrame) {
						stdSoundGenCount++;
					}
				}
				for (i = 0; i < agNew->soundGenCount; ++i) {
					const auto& key = agNew->soundGenKeys[i];
					if (key.startFrame <= lastActionFrame && !key.hasLuaEvent()) {
						newSoundGenCount++;
					}
				}
			}
			if (newSoundGenCount != stdSoundGenCount) {
				mwse::log::getLog() << "[AnimParser] TEST FAIL soundGenCount std=" << int(stdSoundGenCount) << " new=" << int(newSoundGenCount) << std::endl;
			}
			else {
				for (unsigned int i = 0; i < stdSoundGenCount; ++i) {
					auto s1 = &agStd->soundGenKeys[i], s2 = &agNew->soundGenKeys[i];
					// startTime is a deferred calculation in vanilla.
					if (s1->startFrame != s2->startFrame
						|| s1->volume != s2->volume
						|| s1->pitch != s2->pitch
						|| s1->sound != s2->sound) {
						mwse::log::getLog() << "[AnimParser] TEST FAIL soundGenKeys" << std::endl;
						mwse::log::getLog() << "    sound std " << i << ": frame=" << s1->startFrame << ", timing=" << s1->startTime << ", vol=" << int(s1->volume) << ", pitch=" << s1->pitch << ", sound=" << s1->toString() << std::endl;
						mwse::log::getLog() << "    sound new " << i << ": frame=" << s2->startFrame << ", timing=" << s2->startTime << ", vol=" << int(s2->volume) << ", pitch=" << s2->pitch << ", sound=" << s2->toString() << std::endl;
					}
				}
			}
		}

		mwse::log::getLog() << "[AnimParser] Testing end anim=" << meshPath << std::endl;
	}

	const std::unordered_map<std::string, AnimGroupID>& TextKeyParser::getAnimationNameMap() {
		static const auto animationNames = [] {
			std::unordered_map<string, AnimGroupID> names;
			for (auto i = int(AnimGroupID::First); i <= int(AnimGroupID::Last); ++i) {
				names.emplace(se::string::to_lower_copy(TES3_animGroupNames[i]), AnimGroupID(i));
			}
			return names;
		}();
		return animationNames;
	}

	std::string KeyframeDefinition::toCanonicalName(std::string_view name) {
		return se::string::to_lower_copy(name);
	}

	int __cdecl KeyframeDefinition::parseSeqTextKeysToAnimGroups(NI::Sequence* sequence, const char* meshPath, KeyframeDefinition* kfData) {
		kfData->animationGroups = nullptr;
		if (!sequence || !sequence->textKeys) {
			return 0;
		}

		// Call replacement parser.
		TextKeyParser parser(kfData);
		auto groupCount = parser.parse(sequence, meshPath);

		// Test against vanilla function.
		if constexpr (DEBUG_ANIM_PARSER) {
			parser.testResult(sequence, meshPath);
		}

		return groupCount;
	}

}

MWSE_SOL_CUSTOMIZED_PUSHER_DEFINE_TES3(TES3::AnimationGroup)

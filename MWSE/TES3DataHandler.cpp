#include "TES3DataHandler.h"

#include "LuaManager.h"
#include "LuaUtil.h"

#include "LuaAddSoundEvent.h"
#include "LuaAddTempSoundEvent.h"
#include "LuaKeyframesLoadEvent.h"
#include "LuaKeyframesLoadedEvent.h"
#include "LuaLoadedGameEvent.h"
#include "LuaLoadGameEvent.h"
#include "LuaMeshLoadedEvent.h"
#include "LuaMeshLoadEvent.h"
#include "LuaSavedGameEvent.h"
#include "LuaSaveGameEvent.h"

#include "StringUtil.h"
#include "TES3Util.h"

#include "TES3Actor.h"
#include "TES3Alchemy.h"
#include "TES3AnimationGroup.h"
#include "TES3Cell.h"
#include "TES3DialogueInfo.h"
#include "TES3GlobalVariable.h"
#include "TES3GameSetting.h"
#include "TES3MagicEffectController.h"
#include "TES3MobilePlayer.h"
#include "TES3Reference.h"
#include "TES3Region.h"
#include "TES3Sound.h"
#include "TES3Spell.h"
#include "TES3UIManager.h"
#include "TES3WorldController.h"
#include "TES3MobManager.h"

#include "NIBSAnimationManager.h"

#include "MWSEConfig.h"

#include "ReferenceTracker.h"

namespace TES3 {

	Cell* DataHandler::previousVisitedCell = nullptr;
	bool DataHandler::dontThreadLoad = false;
	bool DataHandler::suppressThreadLoad = false;

	//
	// MeshData
	//

	const auto TES3_MeshData_loadMesh = reinterpret_cast<NI::Node * (__thiscall*)(MeshData*, const char*)>(0x4EE0A0);
	NI::Node* MeshData::loadMesh(const char* rawPath) {
		// Allow changing the desired mesh path.
		std::string meshPath = rawPath;
		if (mwse::lua::event::MeshLoadEvent::getEventEnabled()) {
			auto handle = mwse::lua::LuaManager::getInstance().getThreadSafeStateHandle();
			sol::table response = handle.triggerEvent(new mwse::lua::event::MeshLoadEvent(rawPath));
			if (response.valid()) {
				meshPath = response.get_or("path", rawPath);
			}
		}

		// Check the loaded NIF count to see if anything new was loaded.
		auto countBefore = NIFs->count;

		// Actually load the mesh.
		auto mesh = TES3_MeshData_loadMesh(this, meshPath.c_str());

		// If the loaded mesh count increased, send off an event to 
		if (mesh && NIFs->count > countBefore && mwse::lua::event::MeshLoadedEvent::getEventEnabled()) {
			mwse::lua::LuaManager::getInstance().getThreadSafeStateHandle().triggerEvent(new mwse::lua::event::MeshLoadedEvent(meshPath.c_str(), mesh));
		}

		return mesh;
	}

	struct LoadTempMeshNode {
		const char* path;
		NI::Pointer<NI::Node> mesh;
		LoadTempMeshNode* nextNode;

		LoadTempMeshNode(const char* path) {
			const auto ctor = reinterpret_cast<void(__thiscall*)(LoadTempMeshNode*, const char*)>(0x4ED6C0);
			ctor(this, path);
		}

		~LoadTempMeshNode() {
			const auto dtor = reinterpret_cast<void(__thiscall*)(LoadTempMeshNode*)>(0x4EDB70);
			dtor(this);
		}
	};
	static_assert(sizeof(LoadTempMeshNode) == sizeof(NI::HashMap<char*, NI::Pointer<NI::AVObject>>::Node), "Temp mesh load node size mismatch!");

	NI::Pointer<NI::Node> MeshData::loadMeshUncached(const char* rawPath) {
		// Allow changing the desired mesh path.
		std::string meshPath = rawPath;
		if (mwse::lua::event::MeshLoadEvent::getEventEnabled()) {
			auto handle = mwse::lua::LuaManager::getInstance().getThreadSafeStateHandle();
			sol::table response = handle.triggerEvent(new mwse::lua::event::MeshLoadEvent(rawPath));
			if (response.valid()) {
				meshPath = response.get_or("path", rawPath);
			}
		}

		// Actually load the mesh.
		auto mesh = LoadTempMeshNode(meshPath.c_str()).mesh;

		// If the loaded mesh count increased, send off an event to 
		if (mesh && mwse::lua::event::MeshLoadedEvent::getEventEnabled()) {
			mwse::lua::LuaManager::getInstance().getThreadSafeStateHandle().triggerEvent(new mwse::lua::event::MeshLoadedEvent(meshPath.c_str(), mesh));
		}

		return mesh;
	}

	const auto TES3_MeshData_loadKeyframes = reinterpret_cast<KeyframeDefinition * (__thiscall*)(MeshData*, const char*, const char*)>(0x4EE200);
	KeyframeDefinition* MeshData::loadKeyframes(const char* path, const char* sequenceName) {
		// Allow changing the desired mesh path.
		std::string keyframesPath = path;
		std::string sequenceString = sequenceName;

		if (mwse::lua::event::KeyframesLoadEvent::getEventEnabled()) {
			auto handle = mwse::lua::LuaManager::getInstance().getThreadSafeStateHandle();
			sol::table response = handle.triggerEvent(new mwse::lua::event::KeyframesLoadEvent(path, sequenceName));
			if (response.valid()) {
				keyframesPath = response.get_or("path", path);
				sequenceString = response.get_or("sequenceName", path);
			}
		}

		path = keyframesPath.c_str();
		sequenceName = sequenceString.c_str();

		auto keyframeDefinition = TES3_MeshData_loadKeyframes(this, path, sequenceName);
		if (keyframeDefinition && mwse::lua::event::KeyframesLoadedEvent::getEventEnabled()) {
			mwse::lua::LuaManager::getInstance().getThreadSafeStateHandle().triggerEvent(
				new mwse::lua::event::KeyframesLoadedEvent(path, sequenceName, keyframeDefinition)
			);
		}

		return keyframeDefinition;
	}

	const auto TES3_MeshData_releaseMesh = reinterpret_cast<bool (__thiscall*)(MeshData*, NI::Node*)>(0x4EE5B0);
	bool MeshData::releaseMesh(NI::Node* rootNode) {
		return TES3_MeshData_releaseMesh(this, rootNode);
	}

	const auto TES3_MeshData_releaseKeyframes = reinterpret_cast<bool (__thiscall*)(MeshData*, KeyframeDefinition*)>(0x4EE720);
	bool MeshData::releaseKeyframes(KeyframeDefinition* kfData) {
		// Destroy uncached failed loads directly so vanilla does not underflow refCount from 0.
		if (kfData && kfData->refCount == 0 && !kfData->hasLowerSequence()) {
			kfData->destroyUncached();
			return true;
		}
		return TES3_MeshData_releaseKeyframes(this, kfData);
	}

	//
	// GlobalHashContainer
	//

#if MWSE_CUSTOM_GLOBALS
	GlobalVariable* GlobalHashContainer::getVariable(const char* id) const {
		auto itt = cache.find(id);
		if (itt == cache.end()) {
			return nullptr;
		}
		return itt->second;
	}

	void GlobalHashContainer::addVariable(GlobalVariable* value) {
		variables.push_back(value);
		cache[value->name] = value;
	}

	void GlobalHashContainer::addVariableCacheOnly(GlobalVariable* value) {
		cache[value->name] = value;
	}
#endif

	//
	// NonDynamicData
	//

	const auto TES3_NonDynamicData_saveGame = reinterpret_cast<signed char(__thiscall*)(NonDynamicData*, const char*, const char*)>(0x4C4250);
	bool NonDynamicData::saveGame(const char* fileName, const char* saveName) {
		std::string eventFileName = fileName ? fileName : "";
		std::string eventSaveName = saveName;

		// Execute event. If the event blocked the call, bail.
		mwse::lua::LuaManager& luaManager = mwse::lua::LuaManager::getInstance();
		if (mwse::lua::event::SaveGameEvent::getEventEnabled()) {
			const auto stateHandle = luaManager.getThreadSafeStateHandle();
			sol::table eventData = stateHandle.triggerEvent(new mwse::lua::event::SaveGameEvent(saveName, fileName));
			if (eventData.valid() && eventData.get_or("block", false)) {
				return true;
			}

			// Fetch the names back from the event data, in case the event changed them.
			eventFileName = eventData["filename"];
			eventSaveName = eventData["name"];
		}

		luaManager.savePersistentTimers();

		bool saved = TES3_NonDynamicData_saveGame(this, eventFileName.c_str(), eventSaveName.c_str());

		luaManager.clearPersistentTimers();

		// Pass a follow-up event if we successfully saved.
		if (saved && mwse::lua::event::SavedGameEvent::getEventEnabled()) {
			luaManager.getThreadSafeStateHandle().triggerEvent(new mwse::lua::event::SavedGameEvent(eventSaveName.c_str(), eventFileName.c_str()));
		}

		return saved;
	}

	const auto TES3_NonDynamicData_loadGameInGame = reinterpret_cast<bool(__thiscall*)(NonDynamicData*, const char*)>(0x4C4800);
	LoadGameResult NonDynamicData::loadGame(const char* fileName) {
		// Execute event. If the event blocked the call, bail.
		mwse::lua::LuaManager& luaManager = mwse::lua::LuaManager::getInstance();
		std::string eventFileName = fileName ? fileName : "";

		if (mwse::lua::event::LoadGameEvent::getEventEnabled()) {
			const auto stateHandle = luaManager.getThreadSafeStateHandle();
			sol::table eventData = stateHandle.triggerEvent(new mwse::lua::event::LoadGameEvent(fileName));
			if (eventData.valid() && eventData.get_or("block", false)) {
				return LoadGameResult::Block;
			}

			// Fetch the names back from the event data, in case the event changed them.
			// Also add back in the .ess extension.
			eventFileName = eventData["filename"];
			eventFileName += ".ess";
		}

		// Bugfix: Preserve lowestZInCurrentCell when reloading a save in an interior cell.
		// The engine resets it to -FLT_MAX instead of recalculating it if the player is in the same cell before and after loading.
		float* pLowestZInCurrentCell = reinterpret_cast<float*>(0x7B217C);
		float previousLowestZInCurrentCell = *pLowestZInCurrentCell;

		bool loaded = TES3_NonDynamicData_loadGameInGame(this, eventFileName.c_str());

		// Bugfix: In interior, restore previous lowestZInCurrentCell if has been reset.
		if (loaded && TES3::DataHandler::get()->currentInteriorCell != nullptr) {
			if (*pLowestZInCurrentCell == -FLT_MAX) {
				*pLowestZInCurrentCell = previousLowestZInCurrentCell;
			}
		}

		// Pass a follow-up event if we successfully loaded and clear timers.
		if (loaded) {
			DataHandler::previousVisitedCell = nullptr;
			luaManager.clearTimers();
			luaManager.restorePersistentTimers();

			if (mwse::lua::event::LoadedGameEvent::getEventEnabled()) {
				luaManager.getThreadSafeStateHandle().triggerEvent(new mwse::lua::event::LoadedGameEvent(eventFileName.c_str(), fileName == nullptr));
			}

			// Extra things we want to do if we're successfully loading.
			TES3::UI::setSuppressingHelpMenu(false);
		}

		// Update compatibility globals.
		const auto mwseBuildGlobal = TES3::DataHandler::get()->nonDynamicData->findGlobalVariable("MWSE_BUILD");
		if (mwseBuildGlobal) {
			mwseBuildGlobal->value = static_cast<float>(mwse::Configuration::BuildNumber);
		}

		return loaded ? LoadGameResult::Success : LoadGameResult::Failure;
	}

	const auto TES3_NonDynamicData_loadGameMainMenu = reinterpret_cast<bool(__thiscall*)(NonDynamicData*, const char*)>(0x4C4EB0);
	LoadGameResult NonDynamicData::loadGameMainMenu(const char* fileName) {
		// Execute event. If the event blocked the call, bail.
		mwse::lua::LuaManager& luaManager = mwse::lua::LuaManager::getInstance();
		std::string eventFileName = fileName ? fileName : "";

		if (mwse::lua::event::LoadGameEvent::getEventEnabled()) {
			const auto stateHandle = luaManager.getThreadSafeStateHandle();
			sol::table eventData = stateHandle.triggerEvent(new mwse::lua::event::LoadGameEvent(fileName));
			if (eventData.valid() && eventData.get_or("block", false)) {
				return LoadGameResult::Block;
			}

			// Fetch the names back from the event data, in case the event changed them.
			// Also add back in the .ess extension.
			eventFileName = eventData["filename"];
			eventFileName += ".ess";
		}

		bool loaded = TES3_NonDynamicData_loadGameMainMenu(this, eventFileName.c_str());

		// Pass a follow-up event if we successfully loaded and clear timers.
		if (loaded) {
			DataHandler::previousVisitedCell = nullptr;
			luaManager.clearTimers();
			luaManager.restorePersistentTimers();

			if (mwse::lua::event::LoadedGameEvent::getEventEnabled()) {
				luaManager.getThreadSafeStateHandle().triggerEvent(new mwse::lua::event::LoadedGameEvent(eventFileName.c_str()));
			}

			// Extra things we want to do if we're successfully loading.
			TES3::UI::setSuppressingHelpMenu(false);
		}

		// Update compatibility globals.
		const auto mwseBuildGlobal = TES3::DataHandler::get()->nonDynamicData->findGlobalVariable("MWSE_BUILD");
		if (mwseBuildGlobal) {
			mwseBuildGlobal->value = static_cast<float>(mwse::Configuration::BuildNumber);
		}

		return loaded ? LoadGameResult::Success : LoadGameResult::Failure;
	}

	const auto TES3_NonDynamicData_resolveObject = reinterpret_cast<BaseObject * (__thiscall*)(NonDynamicData*, const char*)>(0x4B8B60);
	BaseObject* NonDynamicData::resolveObject(const char* id) {
		return TES3_NonDynamicData_resolveObject(this, id);
	}

	static bool shouldTryInstanceCloneId(const BaseObject* object) {
		if (object == nullptr) {
			return false;
		}

		const auto baseObject = object->getBaseObject();
		if (baseObject == nullptr) {
			return false;
		}

		return baseObject->objectType == ObjectType::Creature
			|| baseObject->objectType == ObjectType::Container
			|| baseObject->objectType == ObjectType::NPC;
	}

	static Reference* findFirstReferenceOfObjectInWorld(const PhysicalObject* object, bool skipDeleted) {
		const mwse::ReferenceTracker::Lock referenceLookupLock;
		if (object == nullptr) {
			return nullptr;
		}

		Reference* firstDeleted = nullptr;
		for (const auto reference : object->getReferences()) {
			if (reference == nullptr || reference->getCell() == nullptr) {
				continue;
			}

			if (!reference->getDeleted()) {
				return reference;
			}

			if (!skipDeleted && firstDeleted == nullptr) {
				firstDeleted = reference;
			}
		}

		return firstDeleted;
	}

	Reference* NonDynamicData::findFirstInstanceOfObjectId(const char* id) {
		if (id == nullptr) {
			return nullptr;
		}

		const auto object = resolveObject(id);
		if (object == nullptr) {
			return nullptr;
		}

		const auto physicalObject = object->asPhysicalObject();
		if (physicalObject == nullptr) {
			return nullptr;
		}

		auto result = findFirstReferenceOfObjectInWorld(physicalObject, false);
		if (result && !result->getDeleted()) {
			return result;
		}

		if (shouldTryInstanceCloneId(object)) {
			const auto cloneId = std::string(id) + "00000000";
			const auto cloneObject = resolveObject(cloneId.c_str());
			if (cloneObject == nullptr) {
				return result;
			}

			const auto cloneResult = findFirstReferenceOfObjectInWorld(cloneObject->asPhysicalObject(), false);
			if (cloneResult) {
				return cloneResult;
			}
		}

		return result;
	}

	Reference* NonDynamicData::findEntityInWorld(BaseObject* object) {
		if (object == nullptr) {
			return nullptr;
		}

		return findFirstReferenceOfObjectInWorld(object->asPhysicalObject(), false);
	}

	const auto TES3_NonDynamicData_resolveReferenceBySourceID = reinterpret_cast<Reference * (__thiscall*)(NonDynamicData*, unsigned int)>(0x4B9180);
	Reference* NonDynamicData::resolveReferenceBySourceID(unsigned int id) {
		return TES3_NonDynamicData_resolveReferenceBySourceID(this, id);
	}

	Spell* NonDynamicData::getSpellById(const char* id) {
		for (const auto spell : *spellsList) {
			if (_stricmp(id, spell->objectID) == 0) {
				return spell;
			}
		}
		return nullptr;
	}

	const auto TES3_NonDynamicData_findScriptByName = reinterpret_cast<Script * (__thiscall*)(NonDynamicData*, const char*)>(0x4BA700);
	Script* NonDynamicData::findScriptByName(const char* name) {
		return TES3_NonDynamicData_findScriptByName(this, name);
	}

	const auto TES3_NonDynamicData_findGlobalVariable = reinterpret_cast<GlobalVariable * (__thiscall*)(NonDynamicData*, const char*)>(0x4BA820);
	GlobalVariable* NonDynamicData::findGlobalVariable(const char* name) const {
#if MWSE_CUSTOM_GLOBALS
		return globals->getVariable(name);
#else
		return TES3_NonDynamicData_findGlobalVariable(this, name);
#endif
	}

	const auto TES3_NonDynamicData_findDialogue = reinterpret_cast<Dialogue * (__thiscall*)(NonDynamicData*, const char*)>(0x4BA8D0);
	Dialogue* NonDynamicData::findDialogue(const char* name) {
		return TES3_NonDynamicData_findDialogue(this, name);
	}

	bool NonDynamicData::addSound(Sound* sound) {
		if (findSound(sound->getObjectID())) {
			return false;
		}

		sounds->push_back(sound);
		return true;
	}

	const auto TES3_NonDynamicData_findSound = reinterpret_cast<Sound * (__thiscall*)(NonDynamicData*, const char*)>(0x4BA7A0);
	Sound* NonDynamicData::findSound(const char* id) {
		return TES3_NonDynamicData_findSound(this, id);
	}

	const auto TES3_NonDynamicData_getSoundGeneratorSound = reinterpret_cast<Sound * (__thiscall*)(NonDynamicData*, Actor*, int)>(0x4C7E60);
	Sound* NonDynamicData::getSoundGeneratorSound(Actor* actor, int index) {
		return TES3_NonDynamicData_getSoundGeneratorSound(this, actor, index);
	}

	const auto TES3_NonDynamicData_findClass = reinterpret_cast<Class * (__thiscall*)(NonDynamicData*, const char*)>(0x4BA6B0);
	Class* NonDynamicData::findClass(const char* id) {
		return TES3_NonDynamicData_findClass(this, id);
	}

	const auto TES3_NonDynamicData_findRace = reinterpret_cast<Race * (__thiscall*)(NonDynamicData*, const char*)>(0x4BA5C0);
	Race* NonDynamicData::findRace(const char* id) {
		return TES3_NonDynamicData_findRace(this, id);
	}

	const auto TES3_NonDynamicData_findFaction = reinterpret_cast<Faction * (__thiscall*)(NonDynamicData*, const char*)>(0x4BA750);
	Faction* NonDynamicData::findFaction(const char* id) {
		return TES3_NonDynamicData_findFaction(this, id);
	}

	static Reference* findFirstReferenceOfObjectInCell(PhysicalObject* object, const Cell* cell, bool skipDeleted) {
		const mwse::ReferenceTracker::Lock referenceLookupLock;
		if (object == nullptr || cell == nullptr) {
			return nullptr;
		}

		for (const auto reference : object->getReferences()) {
			if (reference == nullptr || reference->getCell() != cell) {
				continue;
			}

			if (skipDeleted && reference->getDeleted()) {
				continue;
			}

			return reference;
		}

		return nullptr;
	}

	static Reference* findClosestInteriorReferenceOfObjectInList(const ReferenceList& references, PhysicalObject* object, std::vector<Cell*>& linkedInteriorCells, std::unordered_set<const Cell*>& visitedCells, std::optional<NI::Point3>& linkedExteriorPosition) {
		const auto targetKey = mwse::ReferenceTracker::getLookupKey(object);
		for (const auto reference : references) {
			if (reference == nullptr) {
				continue;
			}

			const auto key = mwse::ReferenceTracker::getLookupKey(reference);
			if (key == nullptr) {
				continue;
			}

			if (key == targetKey) {
				return reference;
			}

			if (reference->baseObject->objectType != ObjectType::Door) {
				continue;
			}

			const auto travelDestination = reference->getAttachedTravelDestination();
			const auto destinationCell = travelDestination ? travelDestination->cell : nullptr;
			if (destinationCell == nullptr) {
				continue;
			}

			if (destinationCell->getIsInterior()) {
				if (!visitedCells.contains(destinationCell)) {
					linkedInteriorCells.push_back(destinationCell);
				}
				continue;
			}

			if (!linkedExteriorPosition.has_value() && travelDestination->destination != nullptr) {
				linkedExteriorPosition = travelDestination->destination->position;
			}
		}

		return nullptr;
	}

	static Reference* findClosestInteriorReferenceOfObject(PhysicalObject* object, Cell* cell, std::unordered_set<const Cell*>& visitedCells, std::optional<NI::Point3>& linkedExteriorPosition) {
		if (object == nullptr || cell == nullptr || !visitedCells.insert(cell).second) {
			return nullptr;
		}

		std::vector<Cell*> linkedInteriorCells;
		if (const auto result = findClosestInteriorReferenceOfObjectInList(cell->persistentRefs, object, linkedInteriorCells, visitedCells, linkedExteriorPosition)) {
			return result;
		}
		if (const auto result = findClosestInteriorReferenceOfObjectInList(cell->temporaryRefs, object, linkedInteriorCells, visitedCells, linkedExteriorPosition)) {
			return result;
		}
		if (const auto result = findClosestInteriorReferenceOfObjectInList(cell->actors, object, linkedInteriorCells, visitedCells, linkedExteriorPosition)) {
			return result;
		}

		for (const auto linkedCell : linkedInteriorCells) {
			const auto result = findClosestInteriorReferenceOfObject(object, linkedCell, visitedCells, linkedExteriorPosition);
			if (result != nullptr) {
				return result;
			}
		}

		return nullptr;
	}

	static int getExteriorGridSearchOrder(int referenceGridX, int referenceGridY, int searchGridX, int searchGridY) {
		const auto dx = referenceGridX - searchGridX;
		const auto dy = referenceGridY - searchGridY;
		const auto ring = std::max(std::abs(dx), std::abs(dy));
		if (ring == 0) {
			return 0;
		}

		if (dy == -ring && dx < ring) {
			return dx + ring;
		}
		if (dx == ring && dy < ring) {
			return 2 * ring + dy + ring;
		}
		if (dy == ring && dx > -ring) {
			return 4 * ring + ring - dx;
		}
		return 6 * ring + ring - dy;
	}

	Reference* NonDynamicData::findClosestExteriorReferenceOfObject(PhysicalObject* object, NI::Point3* position, bool searchForExteriorDoorMarker, int maxGridSearchRadius) {
		const mwse::ReferenceTracker::Lock referenceLookupLock;
		if (object == nullptr) {
			return nullptr;
		}

		const auto dataHandler = DataHandler::get();
		const auto currentInteriorCell = dataHandler ? dataHandler->currentInteriorCell : nullptr;
		if (!searchForExteriorDoorMarker && currentInteriorCell != nullptr) {
			std::unordered_set<const Cell*> visitedCells;
			std::optional<NI::Point3> linkedExteriorPosition;
			const auto result = findClosestInteriorReferenceOfObject(object, currentInteriorCell, visitedCells, linkedExteriorPosition);
			if (result != nullptr) {
				return result;
			}
			if (!linkedExteriorPosition.has_value()) {
				return nullptr;
			}

			return findClosestExteriorReferenceOfObject(object, &linkedExteriorPosition.value(), true, -1);
		}

		const auto searchGridX = position ? Cell::toGridCoord(position->x) : 0;
		const auto searchGridY = position ? Cell::toGridCoord(position->y) : 0;

		Reference* closest = nullptr;
		auto closestGridDistance = std::numeric_limits<int>::max();
		auto closestGridSearchOrder = std::numeric_limits<int>::max();

		for (const auto reference : object->getReferences()) {
			if (reference == nullptr || reference->getDeleted()) {
				continue;
			}

			const auto cell = reference->getCell();
			if (cell == nullptr || cell->getIsInterior()) {
				continue;
			}

			const auto gridX = cell->getGridX();
			const auto gridY = cell->getGridY();
			const auto gridDistance = std::max(std::abs(gridX - searchGridX), std::abs(gridY - searchGridY));
			if (maxGridSearchRadius >= 0 && gridDistance > maxGridSearchRadius) {
				continue;
			}

			const auto gridSearchOrder = getExteriorGridSearchOrder(gridX, gridY, searchGridX, searchGridY);
			if (closest == nullptr || gridDistance < closestGridDistance || (gridDistance == closestGridDistance && gridSearchOrder < closestGridSearchOrder)) {
				closest = reference;
				closestGridDistance = gridDistance;
				closestGridSearchOrder = gridSearchOrder;
			}
		}

		return closest;
	}

	const auto TES3_NonDynamicData_addNewObject = reinterpret_cast<signed char(__thiscall*)(NonDynamicData*, BaseObject*)>(0x4B8980);
	bool NonDynamicData::addNewObject(BaseObject* object) {
		return TES3_NonDynamicData_addNewObject(this, object);
	}

	const auto TES3_NonDynamicData_deleteObject = reinterpret_cast<void(__thiscall*)(NonDynamicData*, BaseObject*)>(0x4B8B20);
	void NonDynamicData::deleteObject(BaseObject* object) {
		TES3_NonDynamicData_deleteObject(this, object);
	}

	const auto TES3_NonDynamicData_respawnContainers = reinterpret_cast<void(__thiscall*)(NonDynamicData*)>(0x4C3B00);
	void NonDynamicData::respawnContainers() {
		TES3_NonDynamicData_respawnContainers(this);
	}

	const auto TES3_NonDynamicData_getCellByGrid = reinterpret_cast<Cell * (__thiscall*)(NonDynamicData*, int, int)>(0x4BAA10);
	Cell* NonDynamicData::getCellByGrid(int x, int y) {
		return TES3_NonDynamicData_getCellByGrid(this, x, y);
	}

	Cell* NonDynamicData::getCellByPosition(float x, float y) {
		int cellX = Cell::toGridCoord(x);
		int cellY = Cell::toGridCoord(y);
		return getCellByGrid(cellX, cellY);
	}

	static std::unordered_map<std::string, Cell*> cellByNameCache;
	static std::recursive_mutex cellByNameCacheMutex;

	static std::string normalizeCellName(std::string_view name) {
		std::string normalized(name);
		se::string::to_lower(normalized);
		return normalized;
	}

	Cell* NonDynamicData::getCellByName(const char* name) {
		if (name == nullptr) {
			return nullptr;
		}

		const auto normalizedName = normalizeCellName(name);
		const std::scoped_lock lock(cellByNameCacheMutex);
		const auto cacheHit = cellByNameCache.find(normalizedName);
		if (cacheHit != cellByNameCache.end()) {
			return cacheHit->second;
		}

		if (cells != nullptr) {
			for (const auto cell : *cells) {
				const auto cellID = cell ? cell->getObjectID() : nullptr;
				if (cellID != nullptr && _stricmp(cellID, name) == 0) {
					cellByNameCache.emplace(normalizedName, cell);
					return cell;
				}
			}
		}

		return nullptr;
	}

	void NonDynamicData::clearCellNameCache(std::string_view name) {
		const std::scoped_lock lock(cellByNameCacheMutex);
		cellByNameCache.erase(normalizeCellName(name));
	}

	void NonDynamicData::clearCellNameCache(const Cell* cell) {
		if (cell == nullptr) {
			return;
		}

		const std::scoped_lock lock(cellByNameCacheMutex);
		std::erase_if(cellByNameCache, [=](const auto& p) { return p.second == cell; });
		clearCellNameCache(cell->getObjectID());
	}

	void NonDynamicData::clearCellNameCache(const Region* region) {
		if (region == nullptr) {
			const auto defaultCellName = DataHandler::get()->getGameSettingString(GMST::sDefaultCellname);
			clearCellNameCache(defaultCellName);
			return;
		}

		const auto name = region->getName();
		if (name == nullptr) {
			return;
		}

		clearCellNameCache(name);
	}

	const auto TES3_NonDynamicData_getRegionById = reinterpret_cast<Region * (__thiscall*)(NonDynamicData*, const char*)>(0x4BA610);
	Region* NonDynamicData::getRegion(const char* id) {
		return TES3_NonDynamicData_getRegionById(this, id);
	}

	MagicEffect* NonDynamicData::getMagicEffect(int id) {
		return magicEffects->getEffectObject(id);
	}

	const auto TES3_NonDynamicData_createReference = reinterpret_cast<Reference*(__thiscall*)(NonDynamicData*, PhysicalObject*, NI::Point3*, NI::Point3*, bool&, Reference*, Cell*)>(0x4C0E80);
	Reference* NonDynamicData::createReference(PhysicalObject* object, NI::Point3* position, NI::Point3* orientation, bool& cellWasCreated, Reference* existingReference, Cell* cell) {
		return TES3_NonDynamicData_createReference(this, object, position, orientation, cellWasCreated, existingReference, cell);
	}

	const auto TES3_NonDynamicData_showLocationOnMap = reinterpret_cast<void(__thiscall*)(TES3::NonDynamicData*, const char*)>(0x4C8480);
	void NonDynamicData::showLocationOnMap(const char* name) {
		auto idLength = strnlen_s(name, 32);
		for (auto cell : *cells) {
			if (cell->name && !cell->getIsInterior() && !cell->getIsMarkerDrawn()) {
				if (_strnicmp(cell->name, name, idLength) == 0) {
					drawCellMapMarker(cell);
				}
			}
		}
	}

	const auto TES3_NonDynamicData_drawCellMapMarker = reinterpret_cast<void(__thiscall*)(TES3::NonDynamicData*, TES3::Cell*, int)>(0x4C8540);
	void NonDynamicData::drawCellMapMarker(Cell* cell, int unused) {
		// Vanilla crash is patched in PatchUtil.cpp
		TES3_NonDynamicData_drawCellMapMarker(this, cell, unused);
	}

	const auto TES3_NonDynamicData_getBaseAnimationFile = reinterpret_cast<const char* (__thiscall*)(const TES3::NonDynamicData*, int, int)>(0x4C2720);
	const char* NonDynamicData::getBaseAnimationFile(int isFemale, int firstPerson) const {
		return TES3_NonDynamicData_getBaseAnimationFile(this, isFemale, firstPerson);
	}

	const auto TES3_NonDynamicData_getGameFile = reinterpret_cast<GameFile* (__thiscall*)(TES3::NonDynamicData*, const char*)>(0x4BAF80);
	GameFile* NonDynamicData::getGameFile(const char* name) {
		return TES3_NonDynamicData_getGameFile(this, name);
	}

	std::reference_wrapper<Skill[27]> NonDynamicData::getSkills() {
		return std::ref(skills);
	}

	std::span<GameFile*> NonDynamicData::getActiveMods() {
		return std::span(activeMods, activeModCount);
	}

	NI::IteratedList<GlobalVariable*>* NonDynamicData::getGlobalsList() const {
		if (globals == nullptr) {
			return nullptr;
		}

		return &globals->variables;
	}

	sol::table NonDynamicData::getMagicEffects_lua(sol::this_state ts) {
		sol::state_view state = ts;
		sol::table results = state.create_table();
		for (const auto& effect : magicEffects->effectObjects) {
			if (effect) {
				results[effect->id + 1] = effect;
			}
		}
		return results;
	}

	bool NonDynamicData::objectExists(std::string_view id) {
		return resolveObject(id.data()) != nullptr;
	}

	//
	// DataHandler::ExteriorCellData
	//

	bool DataHandler::ExteriorCellData::isFullyLoaded() const {
		if (!cell) {
			return false;
		}

		if (state != ExteriorDataLoadingState::Loaded) {
			return false;
		}

		return true;
	}

	//
	// DataHandler
	//

	DataHandler* DataHandler::get() {
		return *reinterpret_cast<TES3::DataHandler**>(0x7C67E0);
	}

	NI::Point3 DataHandler::getLastExteriorPosition() const {
		if (currentInteriorCell && lastExteriorCellPositionX != INT_MAX && lastExteriorCellPositionY != INT_MAX) {
			const auto x = float(lastExteriorCellPositionX * TES3::Cell::exteriorGridWidth);
			const auto y = float(lastExteriorCellPositionY * TES3::Cell::exteriorGridWidth);
			return NI::Point3(x, y, 0.0f);
		}
		else {
			auto macp = TES3::WorldController::get()->getMobilePlayer();
			return macp->reference->position;
		}
	}

	float DataHandler::getLowestZInCurrentCell() const {
		return *reinterpret_cast<float*>(0x7B217C);
	}

	const auto TES3_NonDynamicData_getLandHeightAtPosition = reinterpret_cast<bool(__thiscall*)(const DataHandler*, const NI::Point3&, float*)>(0x48E410);
	bool DataHandler::getLandHeightAtPosition(const NI::Point3& position, float* out_height) const {
		return TES3_NonDynamicData_getLandHeightAtPosition(this, position, out_height);
	}

	sol::optional<float> DataHandler::getLandHeightAtPosition_lua(const NI::Point3& position) const {
		float result = 0.0f;
		if (!getLandHeightAtPosition(position, &result)) {
			return {};
		}
		return result;
	}

	const auto TES3_NonDynamicData_getLandNormalAtPosition = reinterpret_cast<bool(__thiscall*)(const DataHandler*, const NI::Point3&, NI::Point3&)>(0x48E530);
	bool DataHandler::getLandNormalAtPosition(const NI::Point3& position, NI::Point3& out_normal) const {
		return TES3_NonDynamicData_getLandNormalAtPosition(this, position, out_normal);
	}

	sol::optional<NI::Point3> DataHandler::getLandNormalAtPosition_lua(const NI::Point3& position) const {
		NI::Point3 normal;
		if (!getLandNormalAtPosition(position, normal)) {
			return {};
		}
		return normal;
	}

	const auto TES3_NonDynamicData_getLandShapeAtPosition = reinterpret_cast<NI::TriShape * (__thiscall*)(const DataHandler*, const NI::Point3&)>(0x48E660);
	NI::TriShape* DataHandler::getLandShapeAtPosition(const NI::Point3& position) const {
		return TES3_NonDynamicData_getLandShapeAtPosition(this, position);
	}

	const auto TES3_DataHandler_addSound = reinterpret_cast<void(__thiscall*)(DataHandler*, Sound*, Reference*, int, unsigned char, float, bool, int)>(0x48BD40);
	void DataHandler::addSound(Sound* sound, Reference* reference, int playbackFlags, unsigned char volume, float pitch, bool isVoiceover, int unknown) {
		if (sound == nullptr) {
			return;
		}

		if (mwse::lua::event::AddSoundEvent::getEventEnabled()) {
			auto& luaManager = mwse::lua::LuaManager::getInstance();
			const auto stateHandle = luaManager.getThreadSafeStateHandle();
			sol::table eventData = stateHandle.triggerEvent(new mwse::lua::event::AddSoundEvent(sound, reference, playbackFlags, volume, pitch, isVoiceover));
			if (eventData.valid()) {
				if (eventData.get_or("block", false)) {
					return;
				}

				// Override event data.
				sound = eventData["sound"];
				reference = eventData["reference"];
				volume = eventData["volume"];
				pitch = eventData["pitch"];
				isVoiceover = eventData["isVoiceover"];
			}
		}

		TES3_DataHandler_addSound(this, sound, reference, playbackFlags, volume, pitch, isVoiceover, unknown);
	}

	const auto TES3_DataHandler_addSoundById = reinterpret_cast<Sound * (__thiscall*)(DataHandler*, const char*, Reference*, int, unsigned char, float, int)>(0x48BCB0);
	Sound* DataHandler::addSoundById(const char* soundId, Reference* reference, int playbackFlags, unsigned char volume, float pitch, int unknown) {
		return TES3_DataHandler_addSoundById(this, soundId, reference, playbackFlags, volume, pitch, unknown);
	}

	const auto TES3_DataHandler_addTemporarySound = reinterpret_cast<void(__thiscall*)(DataHandler*, const char*, Reference*, int, int, float, bool, Sound*)>(0x48C2B0);
	void DataHandler::addTemporarySound(const char* path, Reference* reference, int playbackFlags, int volume, float pitch, bool isVoiceover, Sound* sound) {
		if (mwse::lua::event::AddTempSoundEvent::getEventEnabled()) {
			auto& luaManager = mwse::lua::LuaManager::getInstance();
			const auto stateHandle = luaManager.getThreadSafeStateHandle();
			sol::table eventData = stateHandle.triggerEvent(new mwse::lua::event::AddTempSoundEvent(path, reference, playbackFlags, volume, pitch, isVoiceover, sound));
			if (eventData.valid()) {
				if (eventData.get_or("block", false)) {
					return;
				}

				// Override event data.
				path = eventData.get_or<const char*>("path", path);
				reference = eventData["reference"];
				volume = eventData["volume"];
				pitch = eventData["pitch"];
				isVoiceover = eventData["isVoiceover"];
				sound = eventData["sound"];
			}
		}

		TES3_DataHandler_addTemporarySound(this, path, reference, playbackFlags, volume, pitch, isVoiceover, sound);
	}

	const auto TES3_DataHandler_getSoundPlaying = reinterpret_cast<SoundEvent * (__thiscall*)(DataHandler*, Sound*, Reference*)>(0x48BBD0);
	SoundEvent* DataHandler::getSoundPlaying(Sound* sound, Reference* reference) {
		return TES3_DataHandler_getSoundPlaying(this, sound, reference);
	}

	const auto TES3_Audio_setBufferVolume = reinterpret_cast<void(__stdcall*)(SoundBuffer*, unsigned char)>(0x4029F0);
	void DataHandler::adjustSoundVolume(Sound* sound, Reference* reference, unsigned char volume) {
		SoundEvent* e = getSoundPlaying(sound, reference);
		if (e) {
			// Active buffer differs between sounds and temp sounds
			SoundBuffer* buffer = e->soundBuffer ? e->soundBuffer : e->sound->soundBuffer;
			TES3_Audio_setBufferVolume(buffer, volume);
		}
	}

	const auto TES3_DataHandler_removeSound = reinterpret_cast<void(__thiscall*)(DataHandler*, Sound*, Reference*)>(0x48C0D0);
	void DataHandler::removeSound(Sound* sound, Reference* reference) {
		TES3_DataHandler_removeSound(this, sound, reference);
	}

	const auto TES3_DataHandler_loadSourceTexture = reinterpret_cast<NI::SourceTexture * (__thiscall*)(TES3::DataHandler*, const char*)>(0x48DB60);
	NI::Pointer<NI::SourceTexture> DataHandler::loadSourceTexture(const char* path) {
		return TES3_DataHandler_loadSourceTexture(this, path);
	}

	const auto TES3_DataHandler_setDisplayCellBorders = reinterpret_cast<void(__thiscall*)(TES3::DataHandler*, bool)>(0x48E0E0);
	void DataHandler::setDisplayCellBorders(bool display) {
		TES3_DataHandler_setDisplayCellBorders(this, display);
	}

	const auto TES3_DataHandler_setActorCollisionBoxesDisplay = reinterpret_cast<void(__thiscall*)(TES3::DataHandler*, bool, bool)>(0x48DCC0);
	void DataHandler::setActorCollisionBoxesDisplay(bool showActorDrawBounds, bool showWireframe) {
		TES3_DataHandler_setActorCollisionBoxesDisplay(this, showActorDrawBounds, showWireframe);
	}

	const auto TES3_DataHandler_updateLightingForReference = reinterpret_cast<void(__thiscall*)(TES3::DataHandler*, TES3::Reference*)>(0x485E40);
	void DataHandler::updateLightingForReference(Reference* reference) {
		TES3_DataHandler_updateLightingForReference(this, reference);
	}

	const auto TES3_DataHandler_updateCellThreadLoader = reinterpret_cast<int(__thiscall*)(DataHandler*, NI::Point3*)>(0x486620);
	int DataHandler::updateCellThreadLoader(NI::Point3* position) {
		return TES3_DataHandler_updateCellThreadLoader(this, position);
	}

	const auto TES3_DataHandler_updateLightingForExteriorCells = reinterpret_cast<void(__thiscall*)(TES3::DataHandler*)>(0x485C50);
	void DataHandler::updateLightingForExteriorCells() {
		TES3_DataHandler_updateLightingForExteriorCells(this);
	}

	const auto TES3_DataHandler_updateLightsBetweenCells = reinterpret_cast<void(__thiscall*)(TES3::DataHandler*, TES3::Cell*, TES3::Cell*)>(0x485A70);
	void DataHandler::updateLightsBetweenCells(Cell* cell, Cell* otherCell) {
		TES3_DataHandler_updateLightsBetweenCells(this, cell, otherCell);
	}

	// Incremental replacement for updateLightingForExteriorCells: on a clean 1-step exterior cross, relight
	// only the light-application pairs that touch a newly-loaded cell (the retained cells re-apply an
	// identical result and the dropped row self-cleans on unload), else fall back to the full relight.
	void DataHandler::relightExteriorCellsAfterCross() {
		constexpr auto InvalidGridCoord = 0x7FFFFFFF;  // sentinel: no prior cross / no leading edge on an axis
		static auto prevCenterX = InvalidGridCoord;
		static auto prevCenterY = InvalidGridCoord;

		const auto cx = centralGridX;
		const auto cy = centralGridY;
		const auto dx = cx - prevCenterX;
		const auto dy = cy - prevCenterY;
		const auto hasPreviousCenter = prevCenterX != InvalidGridCoord && prevCenterY != InvalidGridCoord;
		const auto movedNearby = dx || dy;
		const auto movedIncrementally = std::abs(dx) <= 1 && std::abs(dy) <= 1;
		const auto incremental = hasPreviousCenter && movedNearby && movedIncrementally;
		prevCenterX = cx;
		prevCenterY = cy;
		if (!incremental) {
			updateLightingForExteriorCells();  // first cross / teleport / >1-cell jump: full relight
			return;
		}

		// Leading edge: a column at gridX = cx +/- 1 and/or a row at gridY = cy +/- 1 (both for a diagonal).
		const auto newGridX = dx ? cx + dx : InvalidGridCoord;
		const auto newGridY = dy ? cy + dy : InvalidGridCoord;

		Cell* cells[9] = {};
		bool isNew[9] = {};
		for (auto i = 0u; i < 9u; ++i) {
			auto* ecd = exteriorCellData[i];
			if (!ecd || !ecd->isFullyLoaded()) {
				continue;
			}
			cells[i] = ecd->cell;
			isNew[i] = (dx != 0 && cells[i]->getGridX() == newGridX) || (dy != 0 && cells[i]->getGridY() == newGridY);
		}

		// Clean only the new cells' lights; retained cells keep their already-valid applied state.
		for (auto i = 0u; i < 9u; ++i) {
			if (!isNew[i]) {
				continue;
			}
			for (auto ref : cells[i]->actors) ref->detachDynamicLightFromAffectedNodes();
			for (auto ref : cells[i]->persistentRefs) ref->detachDynamicLightFromAffectedNodes();
			for (auto ref : cells[i]->temporaryRefs) ref->detachDynamicLightFromAffectedNodes();
		}

		// Re-apply only the (cell -> neighbour) pairs that touch a new cell. The grid is row-major over
		// a 3x3 block (index = row * 3 + col); neighbours are the in-bounds Moore neighbourhood incl. self.
		for (auto i = 0; i < 9; ++i) {
			if (!cells[i]) {
				continue;
			}
			const int col = i % 3, row = i / 3;
			for (int r = row - 1; r <= row + 1; ++r) {
				if (r < 0 || r > 2) {
					continue;
				}
				for (int c = col - 1; c <= col + 1; ++c) {
					if (c < 0 || c > 2) {
						continue;
					}
					const int j = r * 3 + c;
					if (cells[j] && (isNew[i] || isNew[j])) {
						updateLightsBetweenCells(cells[i], cells[j]);
					}
				}
			}
		}
	}

	const auto TES3_DataHandler_setDynamicLightingForReference = reinterpret_cast<void(__thiscall*)(DataHandler*, Reference*)>(0x485B00);
	void DataHandler::setDynamicLightingForReference(Reference* reference) {
		TES3_DataHandler_setDynamicLightingForReference(this, reference);
	}

	static bool& TES3_COLLISION_DATA_RESETTING = *reinterpret_cast<bool*>(0x7C9A78);
	static bool& COLLISION_DATA_RESET_COLLISION_GROUPS = *reinterpret_cast<bool*>(0x7C9BCC);
	void DataHandler::updateCollisionGroupsForActiveCells(bool force, bool isResettingData, bool resetCollisionGroups) {
		TES3_COLLISION_DATA_RESETTING = isResettingData;
		COLLISION_DATA_RESET_COLLISION_GROUPS = resetCollisionGroups;
		updateCollisionGroupsForActiveCells_raw(force);
	}

	void DataHandler::updateCollisionGroupsForActiveCells_lua(sol::optional<bool> force, sol::optional<bool> isResettingData, sol::optional<bool> resetCollisionGroups) {
		updateCollisionGroupsForActiveCells(force.value_or(true), isResettingData.value_or(false), resetCollisionGroups.value_or(true));
	}

	const auto TES3_DataHandler_updateCollisionGroupsForActiveCells = reinterpret_cast<void(__thiscall*)(DataHandler*, bool)>(0x488950);
	void DataHandler::updateCollisionGroupsForActiveCells_raw(bool force) {
		TES3_DataHandler_updateCollisionGroupsForActiveCells(this, force);
	}

	const auto TES3_DataHandler_getClosestPrisonReferences = reinterpret_cast<void(__thiscall*)(DataHandler*, Reference**, Reference**)>(0x48EE30);
	void DataHandler::getClosestPrisonReferences(Reference** prisonMarker, Reference** stolenGoods) {
		TES3_DataHandler_getClosestPrisonReferences(this, prisonMarker, stolenGoods);
	}

	const auto TES3_DataHandler_isCellInMemory  = reinterpret_cast<bool(__thiscall*)(const DataHandler*, const Cell*, bool)>(0x484AF0);
	bool DataHandler::isCellInMemory(const Cell* cell, bool unknown) const {
		return TES3_DataHandler_isCellInMemory(this, cell, unknown);
	}

	std::tuple<int, int> DataHandler::getCellBufferSize() const {
		using gExteriorCellBufferSize = se::memory::ExternalGlobal<int, 0x7C9B48>;
		using gInteriorCellBufferSize = se::memory::ExternalGlobal<int, 0x7C9B10>;
		return { gInteriorCellBufferSize::get(), gExteriorCellBufferSize::get() };
	}

	const auto TES3_DataHandler_incrementLoadedRecords = reinterpret_cast<void(__thiscall*)(DataHandler*, int)>(0x48ED70);
	void DataHandler::incrementLoadedRecords(int count) {
		TES3_DataHandler_incrementLoadedRecords(this, count);
	}

	const auto TES3_DataHandler_getTotalLoadedRecordsFraction = reinterpret_cast<float(__thiscall*)(const DataHandler*)>(0x48ED90);
	float DataHandler::getTotalLoadedRecordsFraction() const {
		return TES3_DataHandler_getTotalLoadedRecordsFraction(this);
	}

	std::reference_wrapper<DataHandler::ExteriorCellData* [9]> DataHandler::getExteriorCellData_lua() {
		return std::ref(exteriorCellData);
	}

	void DataHandler::rebuildActiveCellManagerBoundsUnderRoot(NI::Node* root) {
		if (root == nullptr) {
			return;
		}

		auto* storage = root->children.storage;
		auto endIndex = root->children.getEndIndex();

		for (size_t i = 0; i < endIndex; ++i) {
			auto* child = static_cast<NI::AVObject*>(storage[i]);
			if (child == nullptr) {
				continue;
			}

			if (!NI::BSAnimationManager::isExactType(child)) {
				continue;
			}

			auto* manager = static_cast<NI::BSAnimationManager*>(child);
			manager->vTable.asAVObject->updateWorldBound(manager);
		}

		root->vTable.asAVObject->updateWorldBound(root);
	}

	bool DataHandler::rebuildActiveCellManagerBounds() {
		const auto isBackgroundThreadRunning = *reinterpret_cast<volatile const bool*>(&backgroundThreadRunning);
		if (isBackgroundThreadRunning) {
			return false;
		}

		rebuildActiveCellManagerBoundsUnderRoot(worldObjectRoot);
		rebuildActiveCellManagerBoundsUnderRoot(worldPickObjectRoot);

		return true;
	}

	long DataHandler::getGameSettingLong(int id) const {
		return nonDynamicData->GMSTs[id]->value.asLong;
	}

	float DataHandler::getGameSettingFloat(int id) const {
		return nonDynamicData->GMSTs[id]->value.asFloat;
	}

	const char* DataHandler::getGameSettingString(int id) const {
		return nonDynamicData->GMSTs[id]->value.asString;
	}

}

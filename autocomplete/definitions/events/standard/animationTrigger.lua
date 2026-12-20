return {
	type = "event",
	description = [[This event is called when an animation is triggered using the LuaEvent key.]],
	eventData = {
		["reference"] = { type = "tes3reference|nil", readOnly = true, description = "The reference that the animation has been triggered on. This is `nil` when the engine updates an animation without a reference. The engine does that to pose the character image in the menus, and when the player equips a weapon." },
		["name"] = { type = "string", readOnly = true, description = "The name of the animation triggered." },
		["param"] = { type = "string|nil", readOnly = true, description = "The parameter string associated with the animation." },
	},
	filter = "name",
}

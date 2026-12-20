return {
	type = "event",
	description = [[This event fires after MWSE parses the text keys and before it builds the animation groups. Handlers can add, remove, or edit text keys.

Do not load or remove animations in this handler. The loader has not yet cached the keyframe definition, and the handler can run on the cell loader thread.]],
	related = { "meshLoad", "keyframesLoad", "keyframesLoaded" },
	eventData = {
		["path"] = {
			type = "string",
			description = "The path to the keyframes file, relative to Data Files\\Meshes.",
		},
		["textKeys"] = {
			type = "{time: number, key: string, value: string}[]",
			description = "An array of the loaded text key definition. Entries can be modified or inserted as tables with the keys `time`, `key`, and `value`.",
		},
	},
	filter = "path",
}

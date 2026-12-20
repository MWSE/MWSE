return {
	type = "value",
	readOnly = true,
	description = [[A copy of the list of keyframe definitions. Add one to the source index to look up a definition. Empty slots are `nil`. The copy does not keep the definitions alive. If the actor's model or any animation source changes, read this property again.]],
	valuetype = "tes3keyframeDefinition[]",
}

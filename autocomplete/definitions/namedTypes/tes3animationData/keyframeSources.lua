return {
	type = "value",
	readOnly = true,
	description = [[The sequence groups of each animation source applied to this actor. The first three entries are the vanilla animation sources, and any additional entries are custom animation sources. Each sequence group holds the sequences for the lower, upper, and left arm body sections. Accessing this property creates a new list of copies; the returned sequence groups are not updated when animation sources are added or changed.]],
	valuetype = "tes3animationDataSequenceGroup[]",
}

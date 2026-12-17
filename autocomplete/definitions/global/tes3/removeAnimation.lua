return {
	type = "function",
	description = [[Unloads an animation that was loaded onto an actor with [`tes3.loadAnimation`](https://mwse.github.io/MWSE/apis/tes3/#tes3loadanimation), or with the 'mesh' parameter of [`tes3.playAnimation`](https://mwse.github.io/MWSE/apis/tes3/#tes3playanimation). The actor's base animations are never affected.

Animation groups that the unloaded file was providing revert to the actor's base animations. They do not revert to another loaded file that also defines them, even if one was loaded earlier.

This does not return animation control to the actor's AI. Use [`tes3.loadAnimation`](https://mwse.github.io/MWSE/apis/tes3/#tes3loadanimation) without a file, or `tes3.playAnimation{ reference = ..., group = 0 }`, to do that.]],
	arguments = {{
		name = "params",
		type = "table",
		tableParams = {
			{ name = "reference", type = "tes3mobileActor|tes3reference|string", description = "The reference to the actor that is having its animations modified." },
			{ name = "file", type = "string", optional = true, description = "The animation base file to unload, using the same path that was passed to load it. e.g. file=\"anim.nif\". If not provided, every animation loaded onto the actor is unloaded." },
		},
	}},
	returns = "removed",
	valuetype = "boolean",
}

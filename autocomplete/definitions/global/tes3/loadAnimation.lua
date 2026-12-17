return {
	type = "function",
	description = [[Loads a keyframe file and applies its animation groups to an actor. The actor's model must already be loaded. Groups missing from the file keep their current animation, which may come from an earlier custom file.

Each file adds a separate animation source until a mod removes the file or the actor unloads. Loading the same file again reapplies its groups. Named groups declared in the file's text keys also become available to [`tes3.playAnimation`](https://mwse.github.io/MWSE/apis/tes3/#tes3playanimation).

Omitting `file` returns control to the AI and reapplies only the groups in the actor's three vanilla animation sources. This affects other mods' overrides of those groups. Groups found only in custom files keep their current animation. Custom files stay loaded and their named groups remain available.

An actor can have up to 125 custom animation files loaded at once. To unload your mod's file, pass its path to [`tes3.removeAnimation`](https://mwse.github.io/MWSE/apis/tes3/#tes3removeanimation). Calling that function without a file unloads all custom files on the actor, including those from other mods.

Raises an error if MWSE cannot load or apply the file. This includes files with no animation groups and attempts to exceed the limit. A skeleton mismatch can go undetected because the loader skips bone checks for non-bipeds.]],
	arguments = {{
		name = "params",
		type = "table",
		tableParams = {
			{ name = "reference", type = "tes3mobileActor|tes3reference|string", description = "The reference to the actor that is having its animations modified." },
			{ name = "file", type = "string", optional = true, description = "The base file for the animation. For `anim.nif`, `xanim.nif`, and `xanim.kf`, pass `file = \"anim.nif\"`. The animation must match the actor's skeleton. Use third-person animations for NPCs and `tes3.player`, and first-person animations for `firstPersonReference`." },
		},
	}},
}

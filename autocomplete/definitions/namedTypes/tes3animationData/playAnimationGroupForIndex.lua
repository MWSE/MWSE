return {
	type = "method",
	description = [[Use `playAnimationGroupForSection` instead.]],
	deprecated = true,
	arguments = {
		{ name = "animationGroup", type = "tes3.animationGroup", description = "The [`tes3.animationGroup`](https://mwse.github.io/MWSE/references/animation-groups/) to play." },
		{ name = "bodySection", type = "tes3.animationBodySection", description = "The [`tes3.animationBodySection`](https://mwse.github.io/MWSE/references/animation-body-sections/) on which to play the animation." },
		{ name = "startFlag", type = "tes3.animationStartFlag", description = "The [`tes3.animationStartFlag`](https://mwse.github.io/MWSE/references/animation-start-flags/) that controls how the group starts." },
		{ name = "loopCount", type = "number", description = "The number of times to repeat the loop section. Pass `0` to play the animation once or `-1` to loop indefinitely." }
	}
}

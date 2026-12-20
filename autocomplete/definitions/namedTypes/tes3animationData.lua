return {
	type = "class",
	description = [[A game object which contains information on actor's animations.

Animations are divided into animation sources. Source 0 is the base source containing all the base animations for every humanoid in the game, including the player (when in third person). These animations come from `base_anim.nif`. Source 1 is for female animations. Any animations present in `base_anim_female.nif` override their male counterparts for humanoid races. For beast races, source 1 animations come from `base_animKnA.nif`. Source 2 holds the custom animations assigned to the actor. Each file loaded with [`tes3.loadAnimation`](https://mwse.github.io/MWSE/apis/tes3/#tes3loadanimation), or with the `mesh` parameter of [`tes3.playAnimation`](https://mwse.github.io/MWSE/apis/tes3/#tes3playanimation), adds a further source.]],
}
# Curtain call

After the final scene closes, the theatre presents a separate curtain-call beat. The unique production cast is collected from the authored scene bindings, and the current stagehand's appearance is included. All performers retain their authored appearance presets. The result widget is opened only after the bow; it continues to use the existing map-travel flow.

The crowd chooses flowers when `2 * score > third star threshold`; below and exactly at half it chooses tomatoes. The outcome is selected once. The crowd throws staggered waves from world-space hand positions. Props use a 16-mesh ring buffer. Swept checks against visible performers deflect the projectile and occasionally trigger an existing physical fall (18% for flowers and 32% for tomatoes per eligible hit, at most two performers down). Impacts do not change the result or block travel. Waves continue in the world behind the result panel until level travel. The cutaway camera and input lock are released on director cleanup.

- Game assets: `/Game/DEV/Stage/Finale` (explicitly cooked).
- Editable poses: `Models/Characters/Base/Base.blend`, rig Action `CurtainCall_Bow`; see [animation rebuild](../Models/StageFinale/CurtainCallBow.md).
- Editable props and import: [StageFinale source](../Models/StageFinale/README.md).
- Dressing room anchors use the `StageDressingRoom` tag and face the stage. Matching `StageDressingDoor` actors open the doors in the theatre side walls. The cast enters at a light jog and disappears inside the masked rooms on the return route. The existing scenario cast bindings determine the stage mark and side.

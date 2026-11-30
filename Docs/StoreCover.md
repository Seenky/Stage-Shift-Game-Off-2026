# Stage Shift: itch.io cover

Open **`Content/Cinematics/StoreCover/L_StageShift_StoreCover`**. This is a standalone artwork set, not a gameplay map. It reuses the in-game characters, scenery, stage, drapes, and logo.

1. Open `LS_StageShift_StoreCover` in Sequencer and lock the viewport to the camera cut.
2. In Movie Render Queue, add that sequence with `L_StageShift_StoreCover` as its map and apply `MRQ_StoreCover_1260x1000`.
3. The preset outputs one PNG frame to `Saved/StageShiftReview/StoreCover/Render`. The camera and both export sizes use the same **63:50** ratio. Export at 630×500 for the smaller listing asset without a crop.

The cast, scenery, lights, camera and logo are separate Outliner items under **Store Cover**. To render without the title, hide the actor **Logo | existing Stage Shift wordmark** in game. The two `AS_StoreCover_*` poses belong exclusively to this level. Do not change the shared character presets or trailer logo material when adjusting this artwork.

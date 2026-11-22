# Walk-to-exit round progression

Main rounds now follow combat (including all waves) -> reward selection -> existing
immediate `AwaitingExit` -> outward gate crossing -> next countdown.
Time alone cannot complete `AwaitingExit`. The cyan floor rails and gate posts appear
only while the exit is available. The HUD announces the exit and restores gameplay input.

`URLChamberExitComponent` owns temporary geometry and swept XY plane crossing detection.
`ARLGameModeBase` owns the round state, rewards, countdown and destination. No new
friend access, asset migration, or level blueprint is required.

## Editing

`/Game/ReflectionLab/Data/Difficulty/DA_DefaultRun`, **Chamber Travel**:

- `Walk To Exit`: enabled by default; disabling restores timed automatic progression.
- `Exit Offset`: XY relative to the game mode arena center (default 1250, 1250 cm).
- `Entry Offset`: next arrival, relative to the same center (default -1250, -1250 cm).
- `Exit Half Width`: half the usable crossing width (default 220 cm).

Keep the gate and arrival inside the walkable map. Crossing from the arena side is
required, including if the player was already outside the gate when it opened.
Reverse crossings and crossings beyond the gate width cannot advance. Crossing consumes
the gate before notifying the mode. Character height is retained, roll root motion is
stopped, and entry teleport checks collision with an arena-center fallback.

Tutorial-only completion and campaign-clear/endless choice retain their existing UI.
Tutorial-to-main progression remains timed. Endless rounds use the same gate after rewards.
Stop/restart/other run states destroy the exit and disable its tick.

## Scope

This reuses the existing arena: walking through the exit transfers the character to
the opposite entry in that arena. It does not stream a new map or generate the proposed
multi-room linear combat layout. Individual arena experiments may reposition the player
when their next encounter begins, as before.

## Validation

Build `ReflectionLabEditor`, then run `Automation RunTests ReflectionLab.Run.`.
The run-flow regression covers reward gating, indefinite exit wait, reverse and lateral
crossings, swept outward crossing, exactly one round advance, opposite entry, campaign
clear, and cleanup. These isolated-world tests do not establish visual quality in Main.

For play validation: clear a main round, select a card, wait for the cyan gate, walk
through it, and check the next countdown at the opposite entry. Also verify pause/resume,
multi-wave rounds and final campaign clear.

## Verified 2026-11-11

- Development Editor build succeeded (Saved/Logs/ChamberTravelBuild.log).
- ReflectionLab.Run.: four tests reported Success, exit status 0
  (Saved/Logs/ChamberTravelTests.log), including the extended exit regression.
- Rendered Main PIE smoke succeeded (Saved/ChamberTravelSmoke/result.json and
  Saved/Logs/ChamberTravelPIE.log): main round 1, reward, 3-second intermission,
  AwaitingExit, 8 seconds stationary, AddMovementInput through the gate, round 2
  countdown at XY (-1250, -1250). Exit geometry and HUD were observed on screen.
- Smoke setup temporarily selected starting round 1 in memory, restored the value,
  and did not save the DataAsset. Enemies were returned to the pool to finish waves;
  movement was supplied by the script through CharacterMovement, not physical WASD.
  This validates progression and walkability, not difficulty or a complete manual run.

Post-reward delay was subsequently removed. Legacy IntermissionDurationSeconds values are ignored and hidden from editing; the regression retains a value of 3 to verify immediate exit availability.


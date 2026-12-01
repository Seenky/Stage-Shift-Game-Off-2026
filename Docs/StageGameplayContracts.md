# Stage gameplay contracts

## Actor availability

`UStageMemberComponent` schedules commands against actor capabilities. To make
an actor temporarily unavailable, a producer calls `AddAvailabilityBlock` and
holds the returned handle until its own restriction expires, is cancelled, or
its source ends play. Release that exact handle with `RemoveAvailabilityBlock`.
An old handle cannot release a newer restriction. A block defaults to no
exemption; the scripted Collapse command ignores only physical recovery.

For example, the character translates a physics fall and recovery into a
`PhysicalRecovery` block. An obstacle can add a separate `Movement` block:
recovering from the fall does not clear the obstacle. Blocking Movement alone
does not block a dialogue command that only needs Speech. Do not add a pair of
source-specific callbacks to StageMember. Availability applies to the whole
actor, not just one scene; do not clear every source at a scene transition.

The `State.Member.Fallen` tag and stage event remain available to authored
reactions. Neither is the source of truth for action admission. Reporting a
reaction event does not automatically create a blocker.

## Receiving props

`Pick Up` publishes a resolved request through its running command. Author the
target IDs, reach, window lead/duration and optional rating as before. The
request owns the candidate list and absolute game-time window. The lower bound
is inclusive and the deadline is exclusive. A zero-duration pickup retains the
existing immediate/untimed path and cannot receive an in-flight catch.

Use the active request for HUD, handoff and catch decisions. Physical reach
and an available carry point remain the responsibility of physics. The cue
can preview authored IDs before a request exists; upcoming does not mean
delivery is open. An accepted catch can finish after the deadline if the same
request is still active; a cancelled command or newer request cannot inherit
that catch. A wrong prop does not complete the request. The runner continues
to own outcomes, scoring and progression.

For a new scene, use a scenario Data Asset with role IDs and target IDs, bind
the actors and props on the production, and connect success and timeout
steps. Reuse an existing command if the mechanics have not changed. Avoid
adding level-specific branches to the stage runner.

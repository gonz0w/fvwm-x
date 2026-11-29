# FVWM-X project

FVWM-X modernizes FVWM3 into a responsive, dependable X11 desktop on Linux,
FreeBSD and OpenBSD. Keep FVWM's efficient single-threaded window-manager core,
process-isolated modules and compatibility with existing configuration files.

Current work, status and execution order belong to
[PROJECT-TRACKER.md](PROJECT-TRACKER.md). This document records scope and the
requirements migration; it is not another backlog.

## Stage-specific guidance

Keep [../policy.toml](../policy.toml) as the sole declaration of selected
modules and dependencies. Directory presence does not select a module. Read the owning work record
and the [method entry](../.agent-temper/METHOD.md#start-here). Follow the
[reading paths](../.agent-temper/docs/reference/workflow.md#find-the-guidance-for-your-next-step)
and applicable local requirements before each action. Read any governing
prerequisites and current exceptions before relying on their scope.
Use the sections of the local rules that govern the action.

| Before this action | Local policy |
| --- | --- |
| Select or resume work | [work and issue selection](policy/work.md) |
| Plan or run verification | [verification](policy/verification.md) |
| Plan or review a user-facing change | [UI and UX guidance](#ui-and-ux-guidance) |
| Resolve a permission or review boundary | [action authority](policy/authority.md) |
| Choose or apply an optional role | [optional role selection](policy/routing.md) |

## Product constraints

Read the canonical [product and compatibility contracts](policy/product.md#product-constraints).

## Monitor and HiDPI requirements migration

Read the canonical [product and compatibility contracts](policy/product.md#monitor-and-hidpi-requirements-migration).

## Documentation ownership

Read the canonical [documentation and method maintenance](policy/documentation.md#documentation-ownership).

## Agent Temper composition and project decisions

Adopt the pinned [Agent Temper method](../.agent-temper/METHOD.md) as the portable development
method. The [source record](../.agent-temper/SOURCE.md) identifies the immutable revision and retained
bytes. This project selects the [Codex profile](../.agent-temper/profiles/codex.md) and the
[UI and UX profile](#ui-and-ux-guidance). Existing local
verification and GitHub practices remain local extensions; the bundled GitHub
and strict-test-first profiles are inactive.
This project document and its linked product decisions own product scope. This policy owns development decisions and
authority; it does not replace those product contracts.

### Work authority and finite delivery

Read the canonical [work and delivery contracts](policy/work.md#work-authority-and-finite-delivery).

### Local contracts and simplicity

Read the canonical [product and compatibility contracts](policy/product.md#local-contracts-and-simplicity).

### Verification and review

Read the canonical [verification and execution contracts](policy/verification.md#verification-and-review).

### Decisions and action authority

Read the canonical [review and action authority](policy/authority.md#decisions-and-action-authority).

### Documentation for readers

Read the canonical [documentation and method maintenance](policy/documentation.md#documentation-for-readers).

### UI and UX guidance

Cam selected the [UI and UX profile](policy/temper-ui-ux/profile.md) in
[issue #414](https://github.com/gonz0w/fvwm-x/issues/414). Read it before changing
FVWM-X desktop controls, their interactions and their user-facing help.
Use the native control and evidence contracts for #57. [Current acceptance](https://github.com/gonz0w/fvwm-x/issues/57)

Use the local design, verification, execution and review policy with the profile.
Plan the affected task and help walkthrough in the owning issue. Reuse applicable
evidence under local policy. Required native, manual or browser checks remain
owned by their existing acceptance issues.

Source: [Agent Temper profile](https://github.com/gonz0w/agent-temper/blob/fc48b1cdd8ad90aea14865bede2d5d97f017eb41/extensions/ui-ux.md) at
`fc48b1cdd8ad90aea14865bede2d5d97f017eb41`, `extensions/ui-ux.md`.
Profile SHA-256: `a247018e72667bc280ac365addcee1540ab1fd1d38ee2834ed48ea6ecea4a65e`.
[Retained BSD-3-Clause license](policy/temper-ui-ux/LICENSE) from the same revision's
`LICENSE`, SHA-256 `1bc9ce76b659a58c7b8edb88304880f36fd2a005f7b7f3349d1efc860d8deb87`.

### Maintenance of the method

Read the canonical [documentation and method maintenance](policy/documentation.md#maintenance-of-the-method).

### Codex routing selection and policy change — 2026-10-24

Read the canonical [codex routing and resources](policy/routing.md#codex-routing-selection-and-policy-change--2026-10-24).

## Terra product routing update — 2026-10-27

Read the canonical [codex routing and resources](policy/routing.md#terra-product-routing-update--2026-10-27).

## Explicit policy selection

The owner-selected modular adoption in [issue #282](https://github.com/gonz0w/fvwm-x/issues/282)
uses root [policy.toml](../policy.toml) as the sole selected-module record. Use the [stage-specific guidance](#stage-specific-guidance) before work.
Linked local contracts retain their existing applicability. PROJECT remains the entry point and retains
its prior heading anchors as pointers to the canonical extracted clauses.

Compatible stronger rules apply together. The owner controls required-policy,
selection, exception and authority changes through the existing work/review process.
The manifest describes composition; it does not authorize actions or supersede prose.
Historical finite approvals remain expired for this work; selection does not renew
WIP lanes, host permissions, check/hook waivers or operational authority.

The [manually invoked selection checker](../tools/temper/SOURCE.md) reads inert declared data.
It is outside the retained method bundle and is not wired into CI, hooks or gates.
Mechanical success leaves policy meaning, source trust, approval, check applicability
and execution/integration authority unverified. Use only an already authorized executor;
missing required checks remain unavailable and block their dependent acceptance.

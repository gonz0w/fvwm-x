# FVWM-X development instructions

Use the [project reading route](dev-docs/PROJECT.md#stage-specific-guidance) to find
applicable rules before each action.

Read the pinned [Agent Temper method](.agent-temper/METHOD.md#start-here),
[local project policy](dev-docs/PROJECT.md) and the selected owning work item first.
For interface or associated help work, read the [UI and UX guidance](dev-docs/PROJECT.md#ui-and-ux-guidance).
Product/platform rules below are local
extensions; the method does not choose them. Follow the existing work authority
and required gates. Recorded owner decisions persist across sessions.

FVWM-X is an X11 window manager derived from FVWM3. These are current repository
instructions; retired GSD plans and graph data are historical references.

## Project authority

- Track priorities, decisions, status and verification in
  `dev-docs/PROJECT-TRACKER.md`. Its execution order is authoritative.
  Current user direction is cleanup and measured optimization first; new feature
  pickup stays queued behind the finite handoff in
  `dev-docs/decisions/MODERNIZATION-ORDER-2026-10-25.md`;
  use `dev-docs/decisions/MAINTENANCE-FIRST-BATCHES-2026-10-23.md` for the
  cleanup/dependency queue and approved retirement boundaries.
- Use `dev-docs/PROJECT.md` for scope, `dev-docs/ARCHITECTURE.md` for source
  navigation, and `dev-docs/DEVELOPERS.md` for conventions and change contracts.
- `dev-docs/WORKFLOW.md` defines upkeep. GSD commands, phases, plugins and graph
  hooks are not required. Do not re-enable retired automation by reading archive
  configuration. Read only documents relevant to the task.

## Architecture and compatibility

- Target X11/XRandR 1.5+ on Linux, FreeBSD Xorg and OpenBSD Xenocara, AMD64/ARM64.
  No native Wayland backend or built-in compositor.
- Keep authoritative X/window state single-threaded in the core; preserve
  dispatch, configuration and command ordering. Do not introduce blocking work
  into the main loop or remove a required ordering/error barrier casually.
- Compatibility is limited to existing FVWM 3.x configuration files and their
  format: keep supported command/directive names, arguments, bindings, functions
  and theme configuration usable without requiring users to rewrite them.
  Stop for a compatibility decision only when a change breaks that configuration
  contract or requires a configuration migration. Internal APIs/ABIs, module
  protocols, exact legacy rendering, incidental timing and error/failure behavior
  do not require compatibility approval. Update shipped consumers and document
  and verify changed behavior. Other explicit product constraints still apply.
  See `dev-docs/decisions/CONFIG-COMPATIBILITY-SCOPE-2026-10-07.md` and
  `dev-docs/decisions/DEPENDENCY-SIMPLIFICATION-2026-10-23.md` for the approved
  Perl-specific and pre-FVWM3 retirement exceptions.
- Scale FVWM-owned UI and geometry, not arbitrary client pixels. X11/EWMH/ICCCM
  and module geometry remain actual pixels. Preserve scale/cache generations.
- Extend UI/services with existing isolated modules and base-system capabilities.
  No new mandatory GUI toolkit or extra desktop packages are implied by cleanup.
- Route managed-window actions through the shared command engine. Change native
  module producers/consumers and installed Perl metadata together; packet types
  are native ABI, not a portable network format.

## Ownership, limits and errors

- Validate external lengths/types and arithmetic before allocation/indexing.
  Bound queues, callbacks and service work. Preserve partial packets and
  per-producer continuations/order; a time budget cannot preempt one blocking call.
- Make ownership explicit across recursive commands, X window destruction,
  callbacks and module teardown. Use death-row cleanup and existing lifetime
  mechanisms; do not free records retained by pending work.
- Reuse existing X contexts, policy, transport, property and cache helpers.
  Prefer typed operation-local state and pure testable policy over new globals.
- Initialize output parameters; return explicit failure status and clean up once.
  Use project allocation/diagnostic helpers and expected asynchronous-X error
  policy. Avoid silent malformed-input failures and unconditional debug prints.

## Code conventions

- C11; generated config.h is first non-comment include in implementation files.
  Follow .clang-format/.editorconfig, tabs in C/headers, 80 columns, LF/final newline
  and local legacy declaration conventions. Avoid unrelated formatting churn.
- New C files/helpers use lower snake case; private helpers are static; preserve
  exported names/prefixes. Reserve initial F in libs filenames for wrappers.
  Use const, void parameter lists and domain types/results consistently.
- New state is explicit or static, not unprefixed global. Preserve local Xlib
  Bool/Window conventions and standard-C bool conventions in pure helpers.
- Four-space Meson indentation; gofmt for project Go; surrounding Perl/Python
  conventions. New Perl enables strict/warnings. Do not restyle vendored code.
- Preserve GPL notices in new C implementations/scripts, not headers. Comments
  explain invariants, ownership and compatibility. No cross-layer .c inclusion.

## Verification and shared-workspace workflow

- Follow `dev-docs/SUPPORT.md` and `dev-docs/BSD.md`. Pure policy needs native unit
  coverage; X-visible behavior needs nested-X Linux integration. Apply relevant
  platform coverage when affected APIs/ABI/build/server behavior or accumulated
  risk requires it, and full acceptance at milestone/release boundaries.
  Physical hardware/toolkits/compositors retain their own checks; emulated
  passes do not establish native-CPU qualification.
- Follow the shared-checkpoint cadence in `dev-docs/WORKFLOW.md`: merge several
  related implementation PRs with separate review/static checks and affected
  incremental compilation when needed. Run runtime policy/X/sanitizer/race/theme
  checks once at a major-feature/shared checkpoint, normally after four to six
  related PRs, not per PR or small helper. A reproduced defect gets its focused
  regression. Early affected-target checks need a concrete changed OS/ABI/build/
  install/server contract or observed failure; do not broaden them automatically.
  Full compiler/feature/install/default-X qualification belongs at milestone/
  release boundaries. Track runtime qualification queued separately from passes;
  do not close an owner before its actual required acceptance is complete.
- Default to one PR per coherent batch: usually six to ten related improvements
  where useful, or a complete reviewable owner slice. Keep related implementation,
  tests, docs, evidence and review fixes together. Reuse owner-controlled
  incremental builds per compiler/feature profile; do not rebuild or run a full
  matrix solely because a PR is created.
- Local macOS uses emulated Linux/BSD where appropriate. Native Linux ASan/UBSan
  execution is a separate qualification; emulated passes are not evidence of
  native execution. Run review, tests, lint and validation locally; do not add
  GitHub Actions, hosted/self-hosted runners or success-status publishers.
  Record failures and remaining gaps honestly.
- Keep work bounded to the owning tracker item and acceptance checkpoint. Preserve
  another thread's edits, builds, VM disks and evidence. Use isolated build dirs.
  Do not implement a broad rewrite, API rename or dependency replacement by inference.
- Native dependency/features/install targets are authoritative in meson.build and
  meson.options. ./build delegates to Python stdlib tooling. Follow INSTALL.md's
  package/backport requirements; a backport assertion is not a vulnerability check.
- Document user-visible features/options in doc/ AsciiDoc. Man pages are primary;
  HTML is optional and derived from the same source. Follow
  `dev-docs/DOCUMENTATION.md`; leave build/release default changes with their owner.
- New verification reports go under dev-docs/verification; proposals/decisions under
  dev-docs/decisions. Keep tracker/source scope and architecture links current.
- Maintain the brief README status when scope or milestones change. GitHub issues
  and Project fields mirror the authoritative tracker manually; use signed,
  author-DCO commits and PR review. See CONTRIBUTING.md and GOVERNANCE.md.
- Newly requested branches default to codex/. Release publishing, credentials and
  upstream notifications have separate ownership from build/test work.

Apply the Codex routing profile selected in local project policy. When useful,
delegate bounded inspection to `temper_workflow`, accepted implementation to
`temper_implementer`, difficult analysis to `temper_analyst`, and separate final
review to `temper_reviewer`. Supply the work item/comments, policy, relevant
files, acceptance, checks and edit boundaries. Follow local escalation, fallback,
resource and execution limits; the lead owns integration and verifies evidence.

## Terra product role

Under the routing policy in dev-docs/PROJECT.md, assign accepted bounded product
documentation, visual inspection, explicitly authorized browser tasks and small
specified UI fixes to `temper_product`. Keep existing role assignments and all
local execution/risk/review limits. The lead may select the recorded Sol
implementer fallback explicitly; missing tools or authority remain blockers.

## Bounded delivery and discoveries

Follow the pinned [workflow](.agent-temper/docs/reference/workflow.md) and
[verification stopping rules](.agent-temper/docs/reference/verification.md#bound-attempts-and-stop)
with this project's selected local policies. Name the selected issues, bounded
outcome, exclusions, lead and integration acceptance in the owning work record.
Related issues may share one coherent delivery; new findings do not join it
automatically. Repair current acceptance, link genuine blockers and return
unrelated bugs or optimizations for milestone prioritization.

Respect the recorded local priority authority, WIP and execution limits; otherwise
use the workflow defaults. Recheck ownership and remaining acceptance on resumption.
Finish an accepted batch before pulling optional work. At an attempt limit or
repeated unexplained failure, preserve evidence and checkpoint/replan rather than
renewing the attempt or broadening scope. Required checks and action authority
remain binding. Preserve current branches/work and record any WIP transition;
no historical exception, new executor, role or permission is activated here.

Before substantial generated output, follow the
[artifact lifecycle](.agent-temper/docs/reference/artifact-lifecycle.md). Record the location, storage limit,
owner and retention trigger in the owning issue. Preserve required evidence,
active work and recovery assets under existing project authority.

# abls-agent-dls

Runtime agent for the Abls-Habitat (DLS).

## Current implementation status

- Runtime based on ABLS-AGENT-LIBS
- Facility fixed to `dls`
- Prefix initialized from `agent_tech_id`
- DLS runtime modules for logic, inputs, outputs, timers, messages and archives
- Main lifecycle implemented with:
  - `Agent_init(...)`
  - `Agent_loop(...)`
  - `Agent_end(...)`

## Build

```sh
./install_deps.sh
./build.sh
```

The plugin owning the audio zone triggers can be configured with `--audio-tech-id`,
`ABLS_AUDIO_TECH_ID`, or the `audio_tech_id` configuration key. It defaults to `AUDIO`.
For each audio emission, the agent requests the `_TRIGGER` named after the zone
in that plugin. If the trigger is missing, the agent logs an error but still
sends the audio message on `AUDIO_ZONE/<zone>`. The previous zone `_DI` pulse
is no longer emitted.

## Plugin reload

The agent subscribes to `<domain_uuid>/DLS/RELOAD/+` on the API broker.
Publish to `<domain_uuid>/DLS/RELOAD/<tech_id>` to reload a plugin. The target
comes from the topic; no payload is required and a payload `tech_id` is ignored.
Empty targets and extra topic levels are rejected.

Initial imports use a temporary `Run_thread_pool` queue. Each imported plugin
resolves its own aliases and runs `Init`. The agent waits for all initial import
tasks to finish, destroys the temporary pool, and remaps all plugins before
starting DLS cycles. Failed imports or pending API regenerations do not delay
startup further.

MQTT reloads use a separate permanent pool and retain the global remap followed
by the imported plugin's `Init`. The agent drains this pool before unloading
plugins at shutdown.
Deploy with an `abls-libs` version where `Run_thread_pool_push` returns `FALSE`
only when the task was not queued: the agent frees rejected tasks.

The API translator, running agent and compiled plugin must use the same
`DLS_ABI_VERSION`. During initial loading, the agent can request regeneration
for an old or incompatible plugin. Every successful API compilation publishes
the same MQTT reload, whether requested by a user or an agent. The agent
rebuilds the plugin locally on that notification and checks its ABI before
activation. A failed MQTT reload does not request another API compilation.
An API/agent mismatch or an unavailable API prevents loading; cached metadata
is not used for this check.

The API's `Include/Dls.h` and this project's `include/dls_plugin.h` must be
updated together when the generated-code/runtime interface changes. Update the
ABI for incompatible structure layouts, function signatures or execution
conventions. A generator fix that does not change the ABI requires an explicit
plugin recompilation if existing plugins must receive it. Deploy the matching
agent executable and installed plugin header together.

Deploy the API and DLS agent together when migrating from the old
`<domain_uuid>/DLS/RELOAD` topic, which is no longer supported.

## Plugin execution status

The agent publishes `{"running_status":"..."}` on
`<domain_uuid>/DLS_STATUS/<tech_id>`, without retain. Internal status-bit
updates on that topic also use `retain=false`.
`Running` is reported after successful loading and initialization of an enabled
plugin, not after its first execution. Disabled plugins report `not running`;
clean unloads report `stopped`, including at agent shutdown. Load failures
report their cause (API, compiler, ABI, or missing
symbol). Status strings are limited to 128 UTF-8 characters; logs keep full
diagnostics. `<domain_uuid>/DLS/SET` with `{tech_id, enable}` changes activation
and publishes the resulting status.

No additional status table or dedicated replay mechanism is introduced.
The API persists the last received status, initially `never started`. A stale
`Running` is not proof that the agent is online. When upgrading an existing
deployment, clear old retained `DLS_STATUS/<tech_id>` messages on the broker
once; non-retained publications do not remove them.

## DLS triggers

Declare a trigger with `#define REQUEST <-> _TRIGGER;`. Any plugin, including
the owner, can request it as an action on every run while the condition is true;
only the owner can read it as a condition. Requests are coalesced and applied at
the end of the owner's run, becoming visible during its next run. Pending
requests are not saved across reloads or restarts. The API and agent must both
support the same DLS ABI.

## Packaging RPM

```sh
./build_rpm.sh
```

Produces the runtime RPM package in `build/`.

## Packaging DEB

```sh
./build_apt.sh --dist bookworm
./build_apt.sh --dist trixie
```

Default target suite is detected from host OS codename (`/etc/os-release`), with `bookworm` fallback.

Useful options:

- `--version-suffix <s>`: override Debian version suffix (example `~trixie`)
- `--no-dist-suffix`: disable automatic `~<suite>` suffix

Produces runtime DEB package and copies normalized artifacts to:

- `build/deb/<suite>/<arch>/`

`build_apt.sh` builds only the native host architecture.

Package signatures are centralized in ABLS-PKGS (both DEB repository metadata and RPM package/repository signatures).

## Release bump + publication

```sh
./bump.sh 1.2.3
```

The release flow:

- tags `v1.2.3` from `trunk`
- merges `trunk` into `main`
- builds RPM + DEB packages
- creates packages locally; publication is handled separately by ABLS-PKGS

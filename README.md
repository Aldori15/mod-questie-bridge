# mod-questie-bridge

An optional AzerothCore module that lets [Questie-335](https://github.com/Aldori15/Questie)
follow live quest availability, rewards, reset timing, and locations.
Install both the module and addon to use these features.

## Features

- Live holidays, fishing tournaments, Scourge Invasion, and Isle of Quel'Danas unlocks.
- Selected daily/weekly quest pools, ICC weekly quests, and Wintergrasp control.
- Quests explicitly disabled by the running AzerothCore server.
- Opt-in player-specific quest availability conditions for customized servers.
- Global questgiver-template restrictions on zone, continent, and world maps.
- Live NPC questgiver-flag filtering and positive overrides in the player's zone.
- Weekly/monthly quest resets and live XP, reputation, and money rates.
- Moving questgiver markers in your current zone, including Orgrim's Hammer and the Skybreaker.
- Phase-dependent locations in supported story areas, including Icecrown, Storm Peaks, and the death knight start.
- World Progress in related Journey quest details and tooltips.

## Installation

Requires an AzerothCore WotLK server you can rebuild and a WoW 3.3.5a (12340) client.

1. Download this repository into `modules/mod-questie-bridge`, or run from your source directory:

   ```sh
   git clone https://github.com/Aldori15/mod-questie-bridge.git modules/mod-questie-bridge
   ```

2. Rerun CMake, rebuild, and install the server.
3. Copy `QuestieBridge.conf.dist` to `QuestieBridge.conf` in the server's `configs/modules` directory.
4. Restart worldserver.
5. Install the matching [Questie-335 addon](https://github.com/Aldori15/Questie), then log in or `/reload`.
6. Run `/qserver`. **Live state** confirms the connection.

No SQL installation is required. Enable **Available Scourge Invasion Quests** or
**Available Sun's Reach Quests** in Questie's icon options to show those quest sets.

## Configuration

Feature switches default to `1` (enabled), except `QuestConditions` and `QuestMinLevels` (both opt-in).
Set an option to `0` to disable it, then run `.reload config`.

| Option | Controls |
| --- | --- |
| `QuestieBridge.Enabled` | Entire bridge |
| `QuestieBridge.Events` | Holidays and event quest unlocks |
| `QuestieBridge.WorldStates` | Requested worldstate values, including the fishing winner |
| `QuestieBridge.Progress` | Scourge activity and World Progress displays |
| `QuestieBridge.Kaluak` | Kalu'ak winner-dependent quests |
| `QuestieBridge.QuestPools` | Daily/weekly quest pool selections |
| `QuestieBridge.QuestDisables` | Quests disabled through the loaded DisableMgr |
| `QuestieBridge.QuestConditions` | Experimental player-specific condition restrictions (opt-in) |
| `QuestieBridge.Questgivers` | Negative live questgiver-flag observations |
| `QuestieBridge.QuestgiverTemplates` | Global template restrictions and required live positive exceptions |
| `QuestieBridge.Wintergrasp` | Wintergrasp quests and questgiver locations |
| `QuestieBridge.ICC` | Weekly quests in the player's current ICC instance |
| `QuestieBridge.Resets` | Weekly/monthly reset timing |
| `QuestieBridge.Phases` | Locations matching the player's story phase |
| `QuestieBridge.Patrols` | Moving questgiver locations in the current zone |
| `QuestieBridge.QuestMinLevels` | Apply per-character minimums from scaling modules. Scans in batches at login, on level/map/zone changes and every 30 seconds. |
| `QuestieBridge.QuestXP` | Quest XP rates and active quest-XP bonuses |
| `QuestieBridge.QuestReputation` | Quest reputation rates and active reputation bonuses |
| `QuestieBridge.QuestMoney` | Ordinary and maximum-level bonus money rates |

Every 100 ms the bridge targets 2 ms of work, up to 64 subscribers and 256 messages.
Long operations can exceed the target. Unfinished snapshots resume in order and expire after four seconds.

For one-minute summaries, set `QuestieBridge.PerformanceLogging = 1` and run `.reload config`.
Timings show calls, total µs and peak µs. Use `updates` for overall time because phases overlap.
Watch for repeated overruns or expired snapshots. Set logging back to `0` when done.

## Checking the connection

| Command | Shows |
| --- | --- |
| `/qserver` | Connection, versions, live state, and catalog reuse counts |
| `/qserver versions` | Compare server and quest data source revisions. Forks can differ. |
| `/qserver levels` | Number of minimum level overrides. Use `/qserver quest <ID>` for one quest. |
| `/qserver quest <quest ID>` | Disable status, local completion, live quest status, reward history and reset progress |
| `/qserver conditions` | Player-specific condition restrictions, when enabled |
| `/qserver giver <NPC ID>` | Global template restriction and unavailable observed spawn IDs |
| `/qserver pool <pool ID>` | Selected quests in a pool; for example, `5678` for raid weeklies |
| `/qserver wintergrasp` | Wintergrasp control and battle state |
| `/qserver icc` | Weekly quests in your current ICC instance |
| `/qserver resets` | Next weekly/monthly resets |
| `/qserver phases` | Story-phase location filtering |
| `/qserver patrol [NPC ID]` | Live moving questgiver positions |
| `/qserver xp` | Quest XP rates and active bonuses |
| `/qserver rep [faction ID]` | Reputation modifiers and faction quest rates |
| `/qserver money` | Ordinary and maximum-level bonus money rates |

## Behavior

Changes normally appear within a few seconds. Rehover or reopen reward displays to refresh them.
Stable catalogs are cached; event activity, progress, pool selections, and player-specific
changes send smaller complete updates without retransmitting the catalog.
Matching ACKs renew subscriptions without forcing state rebuilding. Regular verification still runs.
NPC sampling visits the player's visible objects, with positions and visibility checked individually.
Rate changes through `.reload config` and `.reload reputation_reward_rate` need no addon reload
or corrections regeneration. XP bonuses do not increase the maximum-level money bonus.
Reward previews can differ from final awards because of server rounding, caps, or custom rules.

The bridge reports global questgiver-template restrictions across all map zoom levels.
Live NPC spawn observations take precedence locally, including scripted questgiver
grants. Questgiver observations and patrol samples require the creature to be present
at the player's client and pass current distance, phasing, and detection checks.
Distant loaded creatures do not supply live overrides; their template restrictions still apply.

Questgiver restrictions affect NPC queststarter markers and relevant tooltip lines, not quest
eligibility, objectives, turn-ins, or item/gameobject starters. Missing, expired, or
oversized server data restores Questie's normal static behavior.

Patrol markers follow loaded, visible NPCs in your current zone; remote maps keep static locations
and patrol lines. Phase filtering applies within your current subarea. Quest prerequisites,
visibility settings, and manually hidden quests still apply.

Unavailable server information restores Questie's usual behavior. The bridge does not change
quest rewards, requirements, or reset schedules, and players without the addon can play normally.
Entirely new custom quests still need addon data. For a protocol mismatch, install matching builds.
Include `/qserver` output when [reporting an issue](https://github.com/Aldori15/mod-questie-bridge/issues).

## Experimental quest conditions

Set `QuestieBridge.QuestConditions = 1` and run `.reload config` to hide quest starters blocked by
supported rewarded quest (8), level (27) or quest state (47) rules. Accepted quests are unaffected.
This defaults to off.

Known rules are checked with player state. Newly conditioned quests are discovered about every
10 seconds. Run `.reload config` after a conditions reload to force a fresh scan.

## Protocol

Protocol **23** requires a matching addon. `INFO~1` remains the independent version
diagnostic handshake; a mismatch restores static addon behavior without downgrading.

Snapshots retain `BEGIN` / `PART` / `END`, with compact capabilities in the same field:

```text
WATCH~23~token~worldstateIds~knownCatalogIdOrDash
BEGIN~23~token~sequence~mask~wireRowCount~partCount~catalogId~catalogRowsOrR
PART~23~token~sequence~partIndex~row;row;...
END~23~token~sequence
```

The mask contains one to four uppercase, eight-digit hexadecimal 32-bit words,
lowest capability range first, separated by `.`. Trailing zero words are omitted;
the empty mask is `00000000`. All current capabilities together are `000FFFFF`.
These permanent wire bits are independent of the internal configuration flags:

| Bit | Capability | Bit | Capability |
| --- | --- | --- | --- |
| 0 | EVENTS | 9 | RESETS |
| 1 | VALUES | 10 | PHASES |
| 2 | SCOURGE | 11 | PATROLS |
| 3 | QUELDANAS | 12 | QUESTXP |
| 4 | KALUAK | 13 | QUESTREP |
| 5 | HEARTBEAT | 14 | QUESTMONEY |
| 6 | QUESTPOOLS | 15 | QUESTDISABLES |
| 7 | WINTERGRASP | 16 | QUESTGIVERS |
| 8 | ICC | 17 | QUESTGIVERTEMPLATES |
| | | 18 | QUESTCONDITIONS |
| | | 19 | QUESTMINLEVELS |

Bits 20–127 are unassigned and rejected when set. Each word is decoded separately to
preserve Lua 5.1 numeric precision.

Messages use addon prefix `QSTSVR` and a maximum 240-byte payload. Snapshot row data is packed
into parts of at most 150 bytes, with at most 4,096 logical rows and 1,024 transmitted parts per snapshot.
Tokens are 1–32 alphanumeric characters; sequences are positive integers up to `9007199254740991`.
The client validates tokens, sequences, counts, and every row before atomic replacement; incomplete
batches are discarded after five seconds. State expires after 30 seconds without a valid snapshot or heartbeat.
A valid `INFO READY` permits waiting up to 30 seconds from WATCH for initial delivery;
BEGIN still starts a fixed five-second assembly deadline. INFO never renews quest-state freshness.

Catalog IDs are 64 uppercase hexadecimal SHA-256 digits identifying shared contents and capabilities.
A numeric `catalogRowsOrR` declares the shared prefix of a full batch; `R` reuses a matching fresh catalog.
`wireRowCount` counts transmitted rows; reused rows still count toward the logical limit.
The client publishes only complete validated replacements. Unknown references request a resync.
`WATCH` may advertise a fresh catalog across zone transitions; `-` requests full data, also used if the hint exceeds 240 bytes.

The catalog contains only event definitions (`E:eventId:holidayId:mainStage`), quest-pool
membership (`Q:questId:poolId`), disabled quests (`D:questId`), and `P:QUEST_RESETS`.
The live suffix contains a complete current selection: `P:EVENT_COUNT:n` plus `n` unique
`A:eventId` rows, and `P:POOL_COUNT:n` plus `n` unique `S:questId` rows. Each count is
required when its capability is enabled, including zero; every selected ID must exist
in the catalog. Unselected catalog members are inactive only after full validation.
Progress (`U`), Wintergrasp quest gates (`R`), `SC_ACTIVE`, `WG_STATE`, and `KA_FINISHED`
are live rows, alongside the existing player-specific records. Each accepted snapshot
replaces all live state; partial updates never modify cached catalogs or renew freshness.
Pending snapshots may finish across live changes within their existing delivery deadline;
the next update samples the latest state. Catalog changes and config/template reloads
invalidate pending work.

`QUESTMINLEVELS` sends `P:MIN_COUNT:<quests>` and sorted `L:first-last=level,...` ranges for overrides only.

`QUESTCONDITIONS` requires exactly one `P:QC_COUNT:<count>` row plus that many unique
`C:<questId>` rows, limited to 512 quests. These are negative restrictions only; a zero count grants nothing.
Catalog overflow or insufficient snapshot space omits the capability rather than sending a partial catalog.

Heartbeats (`ALIVE~23~token~sequence~snapshotSequence`) renew only an already fresh, complete snapshot.
Patrol batches are sequenced separately; samples expire after five seconds and never renew quest-state freshness.
`INFO~1` diagnoses versions without establishing or renewing availability state.

## License

GPL-2.0-or-later.

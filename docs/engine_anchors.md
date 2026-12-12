# Engine anchors found with Ghidra (build ChangeNumber 29852, exe timestamp 2026-12-11)

Ghidra project: research/ghidra (BioshockHD). Image base 0x10900000 (ASLR on, so always use offsets from the base).
The exe keeps MSVC RTTI. Ghidra recovered 3,212 named vtables, so engine classes can be found by name.
Most log/debug strings are stripped from this release build.

| Class | vtable (Ghidra address) | Use in the mod |
|---|---|---|
| UObject | 11aa3ee8 | ProcessEvent (call script functions), the object list |
| UClass / UStruct / UFunction / UField / UProperty | 11aa5bb4 / 11aa5e18 / 11aa5a84 / 11a53e0c / 11a53c8c | reflection: find properties and functions by name |
| UEngine / UGameEngine | 11a5408c / 11a86ef0 | hook the per-frame Tick for our network update |
| ULevel / ULevelBase | 11a86438 / 11a86668 | SpawnActor / DestroyActor for remote-player pawns |
| ALevelInfo / AGameInfo | 11a5fd40 / 11a09464 | map, game rules, Login/PostLogin path (PostLogin string used by FUN_10da9b00) |
| AActor / APawn / AController | 119f3f44 / 119f96ec / 119f8824 | |
| APlayerController / AShockPlayerController | 119f84d4 / 119f8b4c | local player |
| AShockPawn / AShockPlayer | 119f8e9c / 119f9a80 | player and enemy bodies |
| UNetDriver / UNetConnection / UChannel / UActorChannel / UPackageMap / UDemoRecDriver | 11a8d2c0 / 11a8d774 / 11a98994 / 11a98ba4 / 11a8d3dc / 11a998f4 | Unreal netcode is still compiled in but unused (see the plan) |
| UConsole | 11a7157c | possibly an in-game console for testing commands |
| UViewport / UWindowsViewport / UClient | 11a893c4 / 11ac2100 / 11a8a248 | input and the overlay |

Next steps: work out which vtable slot is ProcessEvent and where the global object/name arrays live
(through UObject functions referenced from the UObject vtable), then turn them into byte signatures.
That way the DLL still finds them after small game patches.

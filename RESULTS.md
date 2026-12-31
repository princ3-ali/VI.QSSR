# Results

One console, one game version, normal play.

## Does QSSR really run on the GPU?

QSSR keeps its picture history in a memory block that nothing else uses. The payload read 64 places in it, a few seconds to a minute apart.

| QSSR | Places that changed |
| --- | --- |
| On | 52 to 62 of 64, in every look |
| Off | 0 of 64, in every look |

One session lasted over 30 minutes with 16 display rebuilds and more than 19,000 QSSR frames, without a crash. Logs: [start](logs/gpu-proof-start.txt), [long run](logs/gpu-proof-long-run.txt).

## What did not work

| Idea | Result |
| --- | --- |
| Lower the render scale live, without a reset | The game kept rendering 1920x1080. No effect. |
| Change the input size with a graphics reset in busy places | Works, but the picture freezes 0.75 to 0.84 s. Not kept. |
| PSML option bit 4 (dilated motion vectors) | Refused. PS5_QSSRProbe saw the same, `0x8a8a0016` |
| PSML small particle mask input | The game leaves it empty. Its stencil tags ground, sky, vehicles, people, plants and props; no particle tag was seen. Four other 8 bit images were not examined. [Log](logs/particle-mask-search.txt) |
| PSML exposure input | The game's handle is empty on a base PS5, so QSSR's own exposure is used |

## Mistakes worth avoiding

- The address given to PSML for its context is a direct memory **offset**, not a virtual address. A GPU write to it as an address most likely caused one of the crashes.
- On 7.40 the physical address was that offset plus 4 GiB, and PSML mapped the whole block itself.
- A debugger read can report success without reading anything. Check that the data differs from place to place before trusting it.

# Third-party integration points

Dear ImGui and GLFW are fetched by CMake `FetchContent`. Everything else is
optional and plugs in on the roadmap.

| Library | Role | Where |
| --- | --- | --- |
| librw | GPU DFF/COL rendering | src/render/ (behind AWS_USE_LIBRW) |
| GTATools | TXD/IMG/GXT read-write | src/formats/ |
| sa-anim-parser | IFP animations | src/formats/ifp.* |
| libdma | COL meshes | src/formats/col.* |

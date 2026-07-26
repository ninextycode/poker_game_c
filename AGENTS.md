Language standard: C++23

Run cmake configuration with `-DCMAKE_BUILD_TYPE:STRING=Release`.
Run cmake build with `--config Release` and `-j16`

Avoid unnecessary `static_cast` when it hurts readability.
Do not write `data[static_cast<size_t>(idx)]` 
Prefer a simple `data[i]` when conversion can be performed implicitly 

Never attemp to edit files using a terminal command (like "sed", but also others) without an explicit request

Never edit CMakeLists.txt files wihtout an explicit request

Avoid unnecessarily declaring local variables "const"

Aim to preserve comments that describe the logic of the algorithm or computation, as long as it remains relevant

If you want to rebuild and/or run tests, ask me first
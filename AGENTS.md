Language standard: C++23

Run cmake configuration with `-DCMAKE_BUILD_TYPE:STRING=Release`.
Run cmake build with `--config Release`.

Avoid unnecessary `static_cast` when it hurts readability.
Do not write `v[static_cast<size_t>(idx)]` 
Prefer a simple `v[i]`.


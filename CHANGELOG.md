# Changelog

## [0.1.0] - 2026-11-19

Pehli release: npm jaisa CLI, Express++ / Drogon packages ke liye.

- `init` (templates: `minimal`, `starter`), `install` / `i`, `ci`, `add` (`--dev`), `remove`, `update`, `outdated`, `list`
- `run <script>`, `build`, `start`, `test`, `dev` (nodemonpp)
- `search`, `info`, `doctor`, `setup` (apt), `cache path|ls|clean`
- `expresspp.json` + `expresspp-lock.json` (exact version + git commit har package ka)
- npm jaise version ranges: `^`, `~`, `>=`, `<`, `1.x`, `*`, `||`
- Packages GitHub tags se aate hain, ek global store (`~/.cache/expresspp/store`) me ek baar build hote hain: dusre projects me dobara build nahi
- `.expresspp/deps.cmake` + ek target `expresspp_deps` (sab packages ek link line me)
- Lock ke commit se alag code aaye (tag move hua) to install ruk jaata hai
- `mongo-cxx-driver` (nevla ke liye) system pe na ho to source se build
- Koi dependency nahi (khud ka JSON parser), C++17

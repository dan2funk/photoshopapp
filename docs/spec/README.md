# Specification source

`imgcore` / `imgstudio` are the two shipping components defined by the
**software specification** authored in LaTeX (`software-spec-latex`). The
authoritative, complete source lives in the project owner's Google Drive
(`MIT exercise: photoshop / software-spec-latex.zip`).

The `sections/` directory here contains the specification chapters that define
the parts this repository implements at MVP fidelity:

| File | Spec section | Implemented by |
|------|--------------|----------------|
| `sections/01-introduction.tex`     | §1 Introduction, naming conventions | — |
| `sections/02-architecture.tex`     | §2 System architecture, repo layout | repository structure |
| `sections/03-api-conventions.tex`  | §3 C ABI conventions (result codes, handles, versioning, futures, threading) | `imgcore/include/imgcore/core.h` |
| `sections/04-api-core-document.tex`| §4 Core, Document & Layer API | `document.h`, `layer.h` + `document.cpp`, `layer.cpp`, `compositor.cpp` |
| `sections/05-api-image-color.tex`  | §5 Image & Color API | `image.h`, `color.h` + `image.cpp`, `color.cpp` |

Sections 6–12 of the full specification (editing/brush/text/vector APIs, the
I/O + plugin tiers, on-disk formats, the Qt GUI/UX design, the test plan, the
phased delivery plan, and the appendix) are defined in the Drive archive and
are **out of MVP scope** — see `../MVP-STATUS.md` for the exact mapping of what
this repository does and does not implement.

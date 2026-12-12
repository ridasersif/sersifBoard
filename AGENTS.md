# SERSIF BOARD — AGENT GUIDELINES

## STRICT GIT COMMIT & PUSH PROHIBITION (MANDATORY)

- **NEVER run `git commit` under ANY circumstances without explicit written instruction from the user.**
- **NEVER run `git push` under ANY circumstances without explicit written instruction from the user.**
- Do not stage (`git add`), commit, amend, tag, or push changes automatically after completing a task. Leave all working-tree changes ready for the user to inspect and test first, and wait for explicit approval before committing or pushing.

## LANGUAGE PREFERENCE

- Always respond to the user in clear **Modern Standard Arabic (العربية الفصحى)** unless explicitly asked otherwise.

## CORE BINARY SIZE BUDGET & QUALITY GUARDRAIL (MANDATORY)

- **STRICT LIMIT (`<= 6.5 MB`):** The core executable (`SersifBoard.exe` / main release binary) MUST NEVER exceed **`6.5 MB`** (`6,500,000` bytes) without explicit written approval from the user.
- **ZERO COMPROMISE ON PERFORMANCE OR SECURITY:** Never sacrifice runtime performance, security, stability, memory safety, or architectural quality just to squeeze under the size limit.
- **MANDATORY USER ALERT BEFORE EXCEEDING:** If a genuinely necessary feature or dependency makes exceeding **`6.5 MB`** unavoidable, STOP immediately and raise a clear alert to the user explaining:
  1. Why the increase is required,
  2. The exact additional size needed, and
  3. Any extension-based alternative (`.srbext`),
  then wait for the user to explicitly decide how much additional budget (if any) to grant.

## LIVE APP VERIFICATION BEFORE COMPLETION (MANDATORY)

- Never mark a UI/UX or interactive feature complete solely on compilation or unit tests.
- Always deploy the built `SersifBoard.exe`, launch the real application, and verify the modified feature live in the running app (window visibility, layout, interaction, and behavior) before reporting completion to the user.

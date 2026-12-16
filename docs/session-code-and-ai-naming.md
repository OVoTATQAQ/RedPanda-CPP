# Session folders and AI filenames

Enable **Tools > Plugins > Session folders and AI filenames** to open the plugin
panel. The plugin starts disabled on a fresh installation and when upgrading from
the earlier custom build. The IDE remembers the switch across launches. Use
**View > Session folders and AI filenames** to reopen a hidden panel.

Turning the plugin off takes effect immediately. An unsaved tab returns to its
ordinary untitled name and first-save dialog, including in a split view. The IDE
keeps its text and undo history. Previously saved files keep their paths. The
panel closes, discards its in-memory API key and cancels any pending request.
Re-enabling applies the file rules to subsequently created standalone documents.

## Contest drafts

On the **New File Saving** tab, select **Contest drafts for new C/C++ files**,
choose the save folder and click **Apply**. A fresh profile defaults to the
regular rules below. A portable edition can opt in with `Plugins/sessionAI=true`
and `Editor/contest_drafts=true` in the settings file. A root starting with
`~/` is resolved relative to the current user's home folder.

| Action | Result |
| --- | --- |
| Ctrl+N | Start a standalone draft. The proposed path is `yyyy-MM-dd/01.cpp` or `01.c` under the save folder. The date is chosen when the tab opens. C and C++ share the counter. |
| Edit and pause for two seconds | Save the current text to the proposed path. A conflicting name gets a new number. A template left untouched creates no folder or file. |
| F11 or Ctrl+S | Save immediately, even on the first run of an untouched template. Further saves update the same file. |
| Ctrl+W or exit | Save pending edits before closing. On failure, choose Retry, Save As or Cancel. Cancel keeps the unsaved editor open. |
| Ctrl+Shift+T | Reopen the most recently closed draft and restore its caret. **File > Recent contest drafts** lists up to 20 available sources outside the current window. |
| File > View last successfully compiled source | Inspect or copy a read-only snapshot. Each successful executable build replaces the previous snapshot for that draft. |
| Save As | Save a named solution and switch that tab to regular file handling. Any previously saved draft remains on disk. |

The C and C++ templates accept `%INSERT%` for the initial caret. Put it at
the desired indentation inside `main`. The marker is removed by the snippet
engine. Ordinary files opened from disk and project units keep the regular
save workflow. An external edit, deletion or replacement blocks a silent
overwrite. Reloading an external edit switches the document to regular mode.

The plugin stores small per-source JSON records, live-owner locks and one
UTF-8 `.compiled` snapshot per successful draft under `contest-drafts` in the
configuration directory. Snapshots contain source code. Exclude a used profile
from redistribution. With **Auto load last files** enabled, a normal startup
also looks for interrupted drafts, including files saved before the first clean
exit. Recovery checks the recorded hash and skips active owners. Changes since
the last successful write can be lost if the process stops abruptly.

Single-file GCC and Clang executable builds use a process-local temporary
directory keyed by source path and content. The source directory remains the
working directory for runs, problem cases and debugging, so relative paths
such as `freopen("input.txt", ...)` keep their meaning. A clean draft run
collapses the tool output. Diagnostics stay visible. A failed build or edits
made while building cancel the pending run. The regular session and draft
workflows require no AI provider or network connection.

## New file saving settings

Open the panel's **New File Saving** tab. Click **Apply** to use the new settings
for subsequent files. The plugin reads the same directory, naming and provider
preferences as earlier builds.

When enabled, the default folder is under the platform Documents directory at
`RedPandaCPP/Sessions/<local timestamp>_<unique id>`. The home directory is the
fallback for Documents. A session folder is first created on a direct save.
Switching the plugin off and on during a launch reuses the session folder.
The user owns the files and directories created here.

| Setting | Choices |
| --- | --- |
| Save folder | Any absolute path; an empty field uses the default Documents path |
| Subfolder rule | A separate folder for each launch (default), one folder per local calendar day, or the selected folder directly |
| Filename rule | Numbered names such as `untitled1.cpp` (default), or local timestamp names such as `code_2026-11-04_12-30-00-123_1.cpp` |
| First Save | Save directly using the default name (default), or open Save As in the selected folder |

The settings page previews an example path. The source type determines the
extension (C, C++, assembly or text). Daily folders are selected when each standalone file
is created, so new files created after midnight use the next day's folder.

Direct first saves reserve a free name exclusively before writing. Occupied
names receive a numeric suffix. Later saves update the same file. Save As remains
available for a custom location. If a destination folder cannot be created, the
IDE reports it and falls back to Save As. Cancelling Save As keeps the editor
contents and does not create a file. The AI panel's explicit Save with this name
button always saves to an unused name next to the current source file.

## AI filename panel

Open the panel's **AI filename** tab and choose a provider.

| Provider | Default full chat completions URL | Suggested models |
| --- | --- | --- |
| OpenAI | `https://api.openai.com/v1/chat/completions` | `gpt-4o-mini`, `gpt-4.1-mini`, `gpt-4.1` |
| DeepSeek | `https://api.deepseek.com/chat/completions` | `deepseek-chat`, `deepseek-reasoner` |
| Custom (OpenAI compatible) | Enter your provider's full HTTPS URL | Enter your provider's model ID |

The model selector is editable; presets are examples, not a list of supported
models guaranteed by the provider. DeepSeek's `/v1/chat/completions` URL also
works. APIs must accept OpenAI Chat Completions `messages` and return
`choices[0].message.content`. Native Responses, Anthropic or Gemini protocols
are not supported by this client.

Enter the selected provider's API key. Switching providers clears the key and
remembers the endpoint and model for each provider during the session. The active
provider's non-secret configuration is saved when a valid generation request is
sent. Older manually configured endpoints and models are preserved. The key
remains in memory for this run only. The API service may charge for requests.
Provider fields are locked while a request is running.

Select a standalone file, then click **Generate filename**. Only this action sends
the current editor text to the selected API. Files must be nonempty and at most
128 KiB. Requests time out after 30 seconds. Redirects are not followed.

Review or edit the suggested stem and click **Save with this name**. The source
extension and directory are preserved. Names are restricted to ASCII letters,
digits, underscores and hyphens, with Windows reserved device names protected.
Occupied destinations receive a numeric suffix and are never overwritten by the
panel. For previously saved files this performs Save As: the original remains
on disk, and the editor switches to the newly named copy. Project files are not
supported by this panel. A changed, switched or closed editor requires generating
a fresh suggestion before saving.

The built-in endpoint and model are editable examples; any provider must support
the `messages` request and `choices[0].message.content` response format. API errors
leave the editor contents intact. No API key is bundled with the application.

## Installation

Use a build of Red Panda C++ with the file workflow plugin interface. For a
Windows portable build with shared Qt, keep `sessionai.dll` in the
`fileplugins` subdirectory next to `RedPandaIDE.exe`. A Linux hierarchy install
places the module in `<libexecdir>/RedPandaCPP/fileplugins`. A macOS bundle
ships it under `Contents/PlugIns/fileplugins`. Static Qt builds register the
same plugin in the executable and use the same runtime switch.

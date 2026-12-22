# Constants and namespaces in app-cross

## How the app and VPN plugin find data

Both entry points resolve storage through `DataRoot()`. The app passes the
wxWidgets user-local directory as a fallback. The VPN plugin requires the
package directory and supplies no fallback.

| Resource | Owner | Current behavior |
| --- | --- | --- |
| Persistent data | [Storage.cc](src/shared/context/Storage.cc) | The Windows package local folder takes precedence over the supplied fallback. |
| Profiles | `Profiles::Directory(root, constants)` | Validates and lowercases `containers.local`. The default is `<root>/local`. Both callers pass this directory to `FileProfileRepository`. The plugin reads one ID from the VPN configuration. |
| Profile format | [FileProfileRepository.cc](src/shared/business/strategy/FileProfileRepository.cc) | Owns the version 1 `index.json`, index field names, `objects` directory and `.json` suffix. Changes affect existing data. |
| Preferences | `MakePreferencesRepository` | Windows uses the `AppPreferences` local settings key. Other platforms use `preferences.json` in the profile directory. `Preferences::Defaults` and `FromJson` supply missing values and select the crypto backend. |
| Logs | `AppLog::File` | Joins the root, `logs` and the configured filename. Defaults are `app.txt` and `tunnel.txt`. |
| Temporary data | `TemporaryDirectory()` | Packaged Windows uses the package temporary folder. Other builds use the system temporary directory. Consumers include the plugin cache, picker staging under `configuration-imports` and issue attachments under `passepartout-report-*`. |

## Other constants

| Owner | Values |
| --- | --- |
| [Product configuration](../resources/constants.json) | Container names, website and GitHub URLs, email recipients, formats, request timeouts, cache lifetimes, tunnel settings, log formats and filenames. CMake embeds this file and `Constants::Load()` parses it once. |
| [CrossConstants.h](src/shared/context/CrossConstants.h) | App name, version and build number, activation window class and message identifier, import limits, log and import directories, report directory prefix, preferences filename and key, VPN server URI `https://passepartout.profile` and `--demo`. |
| [AppConstantsExtensions.cc](src/app/business/extensions/AppConstantsExtensions.cc) | Builds URLs and email addresses. Hardcoded routes include `passepartout-config/v1/bundle.json`, blog, FAQ, disclaimer, privacy and the tagged changelog path. |
| [Models+Business.h](src/shared/business/extensions/Models+Business.h) | Profile metadata keys `lastUpdate` and `fingerprint`, and the default 1 MiB text limit. |
| [File activation](src/app/platform/FileActivation.cc) and [inbox](src/app/platform/FileActivationInbox.cc) | Own the message format and forwarding deadlines. Injected import settings cap activation batches at 64 files and 64 MiB per message. File readers, the picker and the importer share the 1 MiB per-file cap. |
| [Diagnostics](src/app/observables/DiagnosticsObservable.cc) and [UI adapters](src/app/ui/platform) | 64 KiB comment limit, URL launcher timeout and polling intervals, and HTTPS scheme checks. |
| [Unlocalized.h](src/app/strings/Unlocalized.h) and [shared strings](src/shared/strings) | Author, protocol names, abbreviations, localization keys, catalog lookup and error mappings. |

## Namespace map

Names below are relative to `Passepartout`. Anonymous namespaces hold implementation details.

| Namespace | Responsibility |
| --- | --- |
| `Passepartout` | App context, repositories, managers, observables, views, factories, `CrossConstants`, root paths and the scoped `ThreadContext`. |
| `Constants`, `Models` | Product configuration access and derived values, generated data types. |
| `Paths`, `Files`, `AtomicFile`, `Storage` | Path conversion, bounded reads, atomic writes and storage error handling. |
| `Profiles`, `Preferences`, `Modules`, `Tunnels` | Profile paths and transformations, preference decoding, module helpers and tunnel behavior. |
| `AppLog`, `Issues`, `Errors` | Log paths and logging, issue reports and error presentation. |
| `Strings`, `Strings::Unlocalized`, `DataUnits`, `Changelogs`, `Credits` | Localized and fixed labels, formatting and presentation helpers. |
| `Windows` | Native implementations, including HTTP, preferences, configuration picking and URL launching. Views call their portable interfaces. |

## Thread initialization

The desktop app holds a UI `ThreadContext` from startup through teardown.
Each `Worker` initializes its own context at the start of `Run()` and retains it
until the queue stops. File activation forwarding runs outside that queue, so
its `std::async` task establishes a worker context before reading any files.
The VPN host creates its worker context before running the plugin factories.

On Windows these scopes select STA for the UI and MTA for background work.
Storage, preferences, HTTP and UI adapters rely on their caller's context.
New app-owned threads that use WinRT must establish their own scope at entry.
The VPN host compiles the helper separately so it can load the plugin without
linking the app runtime.

# NOTES

## GitHub Actions build setup (Linux AppImage)

Files touched:
- .github/workflows/build-linux-appimage.yml (new): workflow_dispatch + push master; calls make-installer-linux.yml (Release, AppImage, ccache).
- .github/workflows/make-installer-linux.yml: added `enable_caching` input + apt/ccache cache steps.
- .github/workflows/make-installer-macos.yml / -windows.yml: added workflow_dispatch (kept workflow_call).
- .github/workflows/create-installers.yml: added workflow_dispatch (kept workflow_call).
- .github/workflows/{continuous-integration,check-translations-build,clang-format-applied,gen-lua-def-run,create-release,download-translations-from-crowdin,upload-translatable-strings-to-crowdin,trigger-create-installers-from-comment-on-pr}.yml: triggers -> workflow_dispatch only.

Key entry points:
- AppImage job: .github/workflows/make-installer-linux.yml `release-linux` (AppImage build + upload-artifact).
- Cache steps: make-installer-linux.yml, after checkout, guarded by `inputs.enable_caching`.

Done:
- Linux x86_64 AppImage built in cloud, downloadable artifact; ccache + apt caching enabled.
- Release build, stripped (CPACK_STRIP_FILES=ON, no -g); tests/man/translation CI jobs disabled.

Next:
- Validate workflow on GitHub Actions (cannot build locally).

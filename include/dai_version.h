/* dai_version.h - the ONE place the release number lives.
 *
 * Scheme: UTC date of the version, "-n" counting the releases of that day, the
 * scheme the editor's download page has always shown. The engine, `dai`, the
 * editor, the Windows file properties and tools/release all read it from here.
 *
 * Preprocessor lines only: src/win/version.rc includes this file too.
 * Both lines name the same number; tests/test_release.py holds them together. */
#ifndef DAI_VERSION_H
#define DAI_VERSION_H

#define DAI_VERSION        "2026.12.26-1"
#define DAI_VERSION_COMMAS 2026,12,26,1

#endif /* DAI_VERSION_H */

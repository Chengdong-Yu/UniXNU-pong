# services526: scope native development policy

The old universal dyld output `0xff` is retired. The DEVELOPMENT interface now
permits only native `@`-path dependency resolution for callers without set-ID
privilege. Environment path overrides, custom shared-cache selection, tolerated
insertion failures, library interposing and embedded environment overrides are
not granted. Standard owned HAL/Metal bundles retain native relative dependency
loading; kernel library-validation policy remains a separate explicit boot input.

The selected original22G100 dyld identifies itself as1286.9. Its native Security
constructor at0x27a7c extracts bit0 into its first permission, and bits5..9 at
0x27b70..0x27b94. The corresponding primary Apple1286.10 source identifies these
as the at-path/failed-insertion/interpose/embedded/development/libsystem permissions:
[Apple DyldProcessConfig.cpp](https://github.com/apple-oss-distributions/dyld/blob/dyld-1286.10/dyld/DyldProcessConfig.cpp).
This source is an adjacent published version, not a claim that its binary equals
the selected1286.9. Private bounded native disassembly establishes the bit layout.
No target function is executed.

Ad hoc signatures are no longer sufficient for platform classification. The
explicit DEVELOPMENT root policy requires a regular vnode on the actual
read-only, admitted UUID-bound OS/SystemOS devices. Native bindfs paths follow
retained backing-vnode references (bounded to eight layers), preserving real
mount/device identity. Writable Data cannot gain platform status by self-signing.
Existing developer-application classification stays separate. This is the port's
chosen read-only-root development policy, not Apple certificate/trust-cache
verification. Original code and signature bytes remain unchanged.

The complete selected patch sequence was applied to an isolated source copy;
the new patch was replayed exactly. Source audits do not prove runtime behavior.
The existing development launch-constraint and boot-argument-state0x60 interface
remain explicit review items; no unknown bit meanings are asserted here.
Remaining native boot/obsolete-path qualification precedes upstream integration,
build, the authorized clean installation/Data erase and boot. IMS is paused.

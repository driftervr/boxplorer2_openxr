# Optional Windows code signing

The runtime distribution is not automatically Authenticode-signed. Compile first,
then sign the resulting executable using a certificate from a trusted provider.
For the unified build, the executable is
`boxplorer2_vulkan.exe` under the chosen workspace.

Use the Windows SDK's SignTool from a Developer Command Prompt. If your trusted
code-signing certificate is exposed to the current user's Windows Personal
certificate store by its provider, replace CERTIFICATE_THUMBPRINT with its
actual certificate thumbprint (not the private key):

```bat
signtool sign /sha1 CERTIFICATE_THUMBPRINT /fd SHA256 /tr http://timestamp.digicert.com /td SHA256 "D:\Boxplorer2_openXR_v1.06\boxplorer2_vulkan.exe"
signtool verify /pa /v "D:\Boxplorer2_openXR_v1.06\boxplorer2_vulkan.exe"
```

Follow your certificate provider's instructions for cloud or hardware-backed
keys; never export or share the private key. Timestamp the signature. Rebuilding
or modifying the executable invalidates its signature. If you distribute a
signed executable, calculate its SHA-256 checksum *after* signing. Do not sign
third-party vendor DLLs with your own certificate. Their licenses continue to
apply, and their existing signatures should remain intact.

A private self-signed certificate can be useful on your own test computers but
does not establish public trust. A valid public Authenticode signature identifies
the publisher and protects file integrity; it does not guarantee that Microsoft
Defender SmartScreen will immediately stop showing warnings. No certificate is
included and no signing service is purchased or configured by this release.

Official references:
- https://learn.microsoft.com/en-us/windows/win32/seccrypto/signtool
- https://learn.microsoft.com/en-us/windows/win32/seccrypto/time-stamping-authenticode-signatures
- https://learn.microsoft.com/en-us/windows/apps/package-and-deploy/smartscreen-reputation

Signing does not grant redistribution rights. See THIRD_PARTY_NOTICES.md
before distributing this edition or its components.

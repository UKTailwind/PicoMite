/* mbedTLS's settings on the USB Wi-Fi adapter (usbwifi/dongle), for lwIP's TLS (altcp_tls_mbedtls): the PicoMite's
   (net/mbedtls_config.h), so that the same servers work, with these differences:
   - mbedTLS allocates from the C heap (calloc and free), not from MMBasic's;
   - a whole TLS record in (16 KB, the most a server may send), as on an RP2350 PicoMite;
   - the time is the PicoMite's, sent with each TLS connection (UW_TCP_CONNECT): uw_mbedtls_time in main.c;
   - faster arithmetic for the handshake: the NIST curves' own reduction (MBEDTLS_ECP_NIST_OPTIM) and the assembler
     multiply (MBEDTLS_HAVE_ASM). */
#include <limits.h>
#define MBEDTLS_NO_PLATFORM_ENTROPY
#define MBEDTLS_ENTROPY_HARDWARE_ALT
#define MBEDTLS_SSL_IN_CONTENT_LEN 16384
#define MBEDTLS_SSL_OUT_CONTENT_LEN 4096
#define MBEDTLS_ALLOW_PRIVATE_ACCESS
#define MBEDTLS_HAVE_TIME
#define MBEDTLS_HAVE_TIME_DATE
#define MBEDTLS_PLATFORM_MS_TIME_ALT
#define MBEDTLS_PLATFORM_TIME_TYPE_MACRO long long
#define MBEDTLS_PLATFORM_TIME_MACRO uw_mbedtls_time
extern long long uw_mbedtls_time(long long *tp);
#define MBEDTLS_ECP_NIST_OPTIM
#define MBEDTLS_HAVE_ASM
#define MBEDTLS_CIPHER_MODE_CBC
#define MBEDTLS_ECP_DP_SECP192R1_ENABLED
#define MBEDTLS_ECP_DP_SECP224R1_ENABLED
#define MBEDTLS_ECP_DP_SECP256R1_ENABLED
#define MBEDTLS_ECP_DP_SECP384R1_ENABLED
#define MBEDTLS_ECP_DP_SECP521R1_ENABLED
#define MBEDTLS_ECP_DP_SECP192K1_ENABLED
#define MBEDTLS_ECP_DP_SECP224K1_ENABLED
#define MBEDTLS_ECP_DP_SECP256K1_ENABLED
#define MBEDTLS_ECP_DP_BP256R1_ENABLED
#define MBEDTLS_ECP_DP_BP384R1_ENABLED
#define MBEDTLS_ECP_DP_BP512R1_ENABLED
#define MBEDTLS_ECP_DP_CURVE25519_ENABLED
#define MBEDTLS_KEY_EXCHANGE_RSA_ENABLED
#define MBEDTLS_PKCS1_V15
/* RSA-PSS signatures. RSA_C + PKCS1_V15 only cover RSASSA-PKCS1-v1_5
   (OID sha256WithRSAEncryption). A cert signed RSASSA-PSS carries a
   different signatureAlgorithm OID (rsassa-pss) whose descriptor is
   compiled out without PKCS1_V21, so mbedtls_x509_crt_parse_der fails with
   UNKNOWN_SIG_ALG and the handshake aborts (ERR_CLSD -15) — the same parse
   trap as the missing SHA384_C above. PKCS1_V21 adds the PSS/MGF1 padding;
   X509_RSASSA_PSS_SUPPORT lets the cert parser read the PSS parameters.
   A growing minority of RSA certs (and all RSA certs under TLS 1.3) use PSS. */
#define MBEDTLS_PKCS1_V21
#define MBEDTLS_X509_RSASSA_PSS_SUPPORT
#define MBEDTLS_SHA256_SMALLER
#define MBEDTLS_SSL_SERVER_NAME_INDICATION
#define MBEDTLS_AES_C
#define MBEDTLS_ASN1_PARSE_C
#define MBEDTLS_BIGNUM_C
#define MBEDTLS_CIPHER_C
#define MBEDTLS_CTR_DRBG_C
#define MBEDTLS_ENTROPY_C
#define MBEDTLS_ERROR_C
#define MBEDTLS_MD_C
#define MBEDTLS_MD5_C
#define MBEDTLS_OID_C
/* Needed for WEB TLS CA — loaded CA files are PEM-encoded. Without
   MBEDTLS_PEM_PARSE_C the parser only accepts DER (binary) and silently
   rejects valid PEM input, surfacing as "Failed to parse CA bundle".
   MBEDTLS_BASE64_C is a prerequisite of the PEM parser. */
#define MBEDTLS_PEM_PARSE_C
#define MBEDTLS_BASE64_C
#define MBEDTLS_PKCS5_C
#define MBEDTLS_PK_C
#define MBEDTLS_PK_PARSE_C
#define MBEDTLS_PLATFORM_C
#define MBEDTLS_RSA_C
#define MBEDTLS_SHA1_C
#define MBEDTLS_SHA224_C
#define MBEDTLS_SHA256_C
/* SHA-384 is REQUIRED, not optional. In mbedtls 3.x SHA384_C is a separate
   switch from SHA512_C, and MBEDTLS_MD_CAN_SHA384 is derived only from it.
   Without it the ecdsa-with-SHA384 / sha384WithRSA OID descriptors are
   compiled out (oid.c), so mbedtls_x509_crt_parse_der FAILS to parse any
   certificate signed with SHA-384 — which is every Let's Encrypt ECDSA leaf
   (E5-E8 intermediates) plus many RSA chains. The handshake then aborts
   before verification even runs, surfacing as lwIP ERR_CLSD ("TLS client
   error -15"). Near-zero flash cost: SHA-384 shares sha512.c, already
   compiled via SHA512_C below. */
#define MBEDTLS_SHA384_C
#define MBEDTLS_SHA512_C
#define MBEDTLS_SSL_CLI_C
#define MBEDTLS_SSL_SRV_C
#define MBEDTLS_SSL_TLS_C
#define MBEDTLS_X509_CRT_PARSE_C
#define MBEDTLS_X509_USE_C
#define MBEDTLS_AES_FEWER_TABLES
/* Keep the AES lookup tables in flash (.rodata) instead of generating them
   into RAM (.bss) at runtime. With AES_FEWER_TABLES this saves ~2.6 KB of
   static RAM — nearly the entire static footprint of TLS — at the cost of a
   little flash and a marginal speed hit. Important for enabling TLS on the
   RP2040 WebMite (no PSRAM, 88 KB heap), and free on RP2350. */
#define MBEDTLS_AES_ROM_TABLES

/* TLS 1.2 */
#define MBEDTLS_SSL_PROTO_TLS1_2
#define MBEDTLS_KEY_EXCHANGE_ECDHE_ECDSA_ENABLED
#define MBEDTLS_KEY_EXCHANGE_ECDHE_RSA_ENABLED
#define MBEDTLS_PKCS1_V15
#define MBEDTLS_GCM_C
/* ChaCha20-Poly1305 AEAD. Enables the ECDHE-RSA / ECDHE-ECDSA
   -CHACHA20-POLY1305-SHA256 suites (ssl_ciphersuites.c). Not an interop
   requirement — every server offering ChaCha20 also offers AES-GCM, which
   we already have — but the RP2350 has NO AES hardware, so ChaCha20-Poly1305
   is faster in software than AES-GCM and lets the client prefer it. Only
   prerequisites are CHACHA20_C + POLY1305_C (check_config.h:264); both
   source files were already in the mbedtls tree. */
#define MBEDTLS_CHACHA20_C
#define MBEDTLS_POLY1305_C
#define MBEDTLS_CHACHAPOLY_C
#define MBEDTLS_ECDH_C
#define MBEDTLS_ECP_C
#define MBEDTLS_ECDSA_C
#define MBEDTLS_ASN1_WRITE_C

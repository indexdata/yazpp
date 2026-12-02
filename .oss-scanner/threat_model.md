# Threat model

## What this project does and where untrusted input enters
YAZ++ (yazpp) provides C++ libraries for implementing Z39.50 clients and
servers on top of YAZ, together with a C++ binding for ZOOM. The primary
focus of this audit is validating remote input: requests received by
servers and responses received by clients. Treat remote peers as potentially
malicious, including servers contacted by a YAZ++ or ZOOM C++ client.

All data received from a remote peer is untrusted. This includes protocol
headers and message bodies, search queries, record contents, diagnostics,
and result counts. Local input, including configuration files, command-line
arguments, locally supplied queries, and application callbacks, can be
trusted. This does not make remote data processed under that configuration
or by those callbacks trusted.

## Components that matter most / least
Prioritize memory corruption reachable through remote input in the C++
code: PDU_Assoc network I/O and queues; SocketManager event dispatch;
Z_Assoc GDU decoding and dispatch; Z_Server request processing and record
retrieval; GDU and GDUQueue ownership; RecordCache; and the ZOOM C++
connection, result set, and record wrappers in zoom/.

Look especially for out-of-bounds reads and writes, use-after-free,
double-free, and length or integer handling errors that lead to unsafe
memory access. Pay attention to object lifetimes across callbacks,
connection shutdown, malformed messages, and record caching. Both
server-side request processing and client-side response processing are in
scope, including subsequent processing of records obtained from a remote
peer. A useful finding should demonstrate how attacker-controlled remote
data reaches the affected code through a supported client or server path.

YAZ is a dependency and is enrolled separately. Focus on YAZ++ code and its
use of YAZ APIs; identify root causes wholly within YAZ as dependency issues.

## How to exercise it
Run make check in /src. The src/test_query, src/test_gdu, src/test_server,
and src/test_cache programs exercise query handling, GDU ownership, server
request handling, and record caching.

The src/yaz-my-server and src/yaz-my-client programs exercise the server
and client APIs over the network. The zoom/zclient program exercises the
ZOOM C++ API, and zlint/zlint exercises client interactions with Z39.50
servers. YAZ sources and its build are available in /opt/yaz, including
ztest/yaz-ztest and client/yaz-client for local peer testing. These programs
can be used with local peers without Internet access.

## How you rate severity
Remote input that causes use-after-free, double-free, out-of-bounds memory
access, or repeatable memory leaks is the highest priority. Assess severity
using the demonstrated remote reachability and impact.

## Anything to leave alone
Issues that require malicious local input or configuration are out of scope
unless they can also be triggered by untrusted remote data with trusted local
input and configuration. API misuse by a local application alone is out of
scope unless remote input can trigger it through a supported usage path.

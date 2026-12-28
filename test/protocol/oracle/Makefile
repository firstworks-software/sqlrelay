top_builddir = ../../..

include ../../../config.mk

.SUFFIXES: .lo .obj .cpp

# ports of the oracleprotocol listeners that tnsnames.ora's sqlrelay* aliases
# point at.  they default to what
# test/sqlrelay.conf.d/oracleprotocol.conf.in's @ORACLEPROTOCOLPORTn@ tokens
# default to, so a plain make writes the same tnsnames.ora as before.  set
# them in the environment, or on the make command line, to point the suite at
# an instance on other ports:
#
#	make ORACLEPROTOCOLPORT1=11521 tnsnames.ora
#
ORACLEPROTOCOLPORT1 ?= 1521
ORACLEPROTOCOLPORT2 ?= 1522
ORACLEPROTOCOLPORT3 ?= 1523
ORACLEPROTOCOLPORT4 ?= 1524
ORACLEPROTOCOLPORT5 ?= 1525
ORACLEPROTOCOLPORT7 ?= 1527
ORACLEPROTOCOLPORT8 ?= 1528
ORACLEPROTOCOLPORT9 ?= 1529
ORACLEPROTOCOLPORT12 ?= 1532

# OCI7INCLUDES is for oci7.cpp specifically - it's blank unless the
# legacy OCI7 call interface was detected at configure time, so this
# is a no-op on everything else in this directory
.cpp.lo:
	$(LTCOMPILE) $(CXX) $(CXXFLAGS) $(CXXSTD) $(CPPTESTCPPFLAGS) $(ORACLEINCLUDES) $(OCI7INCLUDES) $(COMPILE) $< $(OUT)$@

.cpp.obj:
	$(CXX) $(CXXFLAGS) $(CXXSTD) $(CPPTESTCPPFLAGS) $(ORACLEINCLUDES) $(OCI7INCLUDES) $(COMPILE) $<

# oracle.class only builds if a jdk is configured, and ojdbc.class only if
# that jdk can also read ojdbc8.jar (java 8 or later) - see
# ORACLEPROTOCOLTESTTARGETS in config.mk.in
#
# oci7, oci7describe and oci7bind only build if the legacy OCI7 call
# interface was detected at configure time - also gated through
# ORACLEPROTOCOLTESTTARGETS in config.mk.in, but via HAVE_OCI7 rather
# than HAVE_JAVA
#
# oracledescribeonly, oracledescribe, oraclemidfetchdescribe,
# oraclelegacyfetch, oracleclrchunks, oracleiterations0,
# oraclebigchunksoff, oraclerefcursorreuse, oraclesplitrequest,
# oraclesplitquery3, oraclesplitresponse, oraclemaxdescriptors,
# oraclemaxfetchrowcount, oracletransaction, oraclereexecuteandfetch,
# oracleverifiernegotiation and oracle9ibootstrap only need rudiments (raw
# sockets), so they build whether or not OCI is configured - they speak the
# oracle wire protocol themselves rather than going through a client library
all: oci8 ociselect ociloginretry oracledescribeonly oracledescribe oraclemidfetchdescribe oraclelegacyfetch oracleclrchunks oracleiterations0 oraclebigchunksoff oraclerefcursorreuse oraclesplitrequest oraclesplitquery3 oraclesplitresponse oraclemaxdescriptors oraclemaxfetchrowcount oracletransaction oraclereexecuteandfetch oracleverifiernegotiation oracle9ibootstrap oracleutf8clob oracleinlinelob $(ORACLEPROTOCOLTESTTARGETS) tnsnames.ora

tnsnames.ora: tnsnames.ora.in
	$(REPLACE) @DONOTEDIT@ "$(DONOTEDIT)" $@.in > $@.out1
	$(REPLACE) @ORACLEPROTOCOLPORT1@ "$(ORACLEPROTOCOLPORT1)" $@.out1 > $@.out2
	$(REPLACE) @ORACLEPROTOCOLPORT2@ "$(ORACLEPROTOCOLPORT2)" $@.out2 > $@.out1
	$(REPLACE) @ORACLEPROTOCOLPORT3@ "$(ORACLEPROTOCOLPORT3)" $@.out1 > $@.out2
	$(REPLACE) @ORACLEPROTOCOLPORT4@ "$(ORACLEPROTOCOLPORT4)" $@.out2 > $@.out1
	$(REPLACE) @ORACLEPROTOCOLPORT5@ "$(ORACLEPROTOCOLPORT5)" $@.out1 > $@.out2
	$(REPLACE) @ORACLEPROTOCOLPORT7@ "$(ORACLEPROTOCOLPORT7)" $@.out2 > $@.out1
	$(REPLACE) @ORACLEPROTOCOLPORT12@ "$(ORACLEPROTOCOLPORT12)" $@.out1 > $@.out2
	$(MV) $@.out2 $@
	$(RM) $@.out1

oracle.class: oracle.java
	$(JAVAC) $<

ojdbc.class: ojdbc.java
	$(JAVAC) -cp ojdbc8.jar $<

oci8: oci8.cpp oci8.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oci8.$(OBJ) $(ORACLELIBS) $(RUDIMENTSLIBS)

oci7: oci7.cpp oci7.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oci7.$(OBJ) $(ORACLELIBS) $(RUDIMENTSLIBS)

oci7describe: oci7describe.cpp oci7describe.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oci7describe.$(OBJ) $(ORACLELIBS) $(RUDIMENTSLIBS)

oci7bind: oci7bind.cpp oci7bind.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oci7bind.$(OBJ) $(ORACLELIBS) $(RUDIMENTSLIBS)

# #10268 - the OCI7 counterpart of oracleutf8clob (#10265), against the
# oracleprotocoloci7utf8 instance.  gated the same way as oci7/oci7describe/
# oci7bind above - only built where the legacy OCI7 call interface was
# detected at configure time
oci7utf8clob: oci7utf8clob.cpp oci7utf8clob.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oci7utf8clob.$(OBJ) $(ORACLELIBS) $(RUDIMENTSLIBS)

# #10272 - the OCI7 counterpart of oracleinlinelob (#10267), against the
# oracleprotocoloci7db2 instance.  gated the same way as oci7/oci7describe/
# oci7bind above - only built where the legacy OCI7 call interface was
# detected at configure time
oci7inlinelob: oci7inlinelob.cpp oci7inlinelob.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oci7inlinelob.$(OBJ) $(ORACLELIBS) $(RUDIMENTSLIBS)

# #10293 - commit, rollback and autocommit on/off, one --sequence= variant
# per run, for capturing those calls against a real server.  gated the same
# way as oci7/oci7describe/oci7bind above - only built where the legacy OCI7
# call interface was detected at configure time
oci7transaction: oci7transaction.cpp oci7transaction.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oci7transaction.$(OBJ) $(ORACLELIBS) $(RUDIMENTSLIBS)

ociselect: ociselect.cpp ociselect.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) ociselect.$(OBJ) $(ORACLELIBS) $(RUDIMENTSLIBS)

ociloginretry: ociloginretry.cpp ociloginretry.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) ociloginretry.$(OBJ) $(ORACLELIBS) $(RUDIMENTSLIBS)

# #10265 - a multibyte clob read against the oracleprotocolutf8 instance,
# in pieces.  needs OCI (not just raw sockets), so it's built with the
# other oci8/ociselect/ociloginretry group above rather than the
# raw-socket group below
oracleutf8clob: oracleutf8clob.cpp oracleutf8clob.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oracleutf8clob.$(OBJ) $(ORACLELIBS) $(RUDIMENTSLIBS)

# #10267 - a clob and a blob column from a non-oracle (db2) backend, read
# back over the OCI8 wire protocol.  needs OCI, so it's built with the
# other oci8/ociselect/ociloginretry/oracleutf8clob group above rather
# than the raw-socket group below
oracleinlinelob: oracleinlinelob.cpp oracleinlinelob.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oracleinlinelob.$(OBJ) $(ORACLELIBS) $(RUDIMENTSLIBS)

# oracleprotocolclient.cpp isn't compiled on its own - it's #include'd by
# the test's main, the same way asserts.cpp is.  the explicit dependency
# below is needed because the .cpp.$(OBJ) suffix rule only depends on
# oracledescribeonly.cpp - without it, editing oracleprotocolclient.cpp
# alone would relink but not recompile, leaving a stale object (see
# AGENTS.md's note on this build tracking no header dependencies)
oracledescribeonly.$(OBJ): oracleprotocolclient.cpp

oracledescribeonly: oracledescribeonly.cpp oracleprotocolclient.cpp oracledescribeonly.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oracledescribeonly.$(OBJ) $(RUDIMENTSLIBS)

# oracleprotocolclient.cpp isn't compiled on its own - it's #include'd by
# the test's main, the same way asserts.cpp is.  the explicit dependency
# below is needed because the .cpp.$(OBJ) suffix rule only depends on
# oracledescribe.cpp - without it, editing oracleprotocolclient.cpp
# alone would relink but not recompile, leaving a stale object (see
# AGENTS.md's note on this build tracking no header dependencies)
oracledescribe.$(OBJ): oracleprotocolclient.cpp

oracledescribe: oracledescribe.cpp oracleprotocolclient.cpp oracledescribe.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oracledescribe.$(OBJ) $(RUDIMENTSLIBS)

# oracleprotocolclient.cpp isn't compiled on its own - it's #include'd by
# the test's main, the same way asserts.cpp is.  the explicit dependency
# below is needed because the .cpp.$(OBJ) suffix rule only depends on
# oraclemidfetchdescribe.cpp - without it, editing oracleprotocolclient.cpp
# alone would relink but not recompile, leaving a stale object (see
# AGENTS.md's note on this build tracking no header dependencies)
oraclemidfetchdescribe.$(OBJ): oracleprotocolclient.cpp

oraclemidfetchdescribe: oraclemidfetchdescribe.cpp oracleprotocolclient.cpp oraclemidfetchdescribe.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oraclemidfetchdescribe.$(OBJ) $(RUDIMENTSLIBS)

# oracleprotocolclient.cpp isn't compiled on its own - it's #include'd by
# the test's main, the same way asserts.cpp is.  the explicit dependency
# below is needed because the .cpp.$(OBJ) suffix rule only depends on
# oraclelegacyfetch.cpp - without it, editing oracleprotocolclient.cpp
# alone would relink but not recompile, leaving a stale object (see
# AGENTS.md's note on this build tracking no header dependencies)
oraclelegacyfetch.$(OBJ): oracleprotocolclient.cpp

oraclelegacyfetch: oraclelegacyfetch.cpp oracleprotocolclient.cpp oraclelegacyfetch.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oraclelegacyfetch.$(OBJ) $(RUDIMENTSLIBS)

# oracleprotocolclient.cpp isn't compiled on its own - it's #include'd by
# the test's main, the same way asserts.cpp is.  the explicit dependency
# below is needed because the .cpp.$(OBJ) suffix rule only depends on
# oracleclrchunks.cpp - without it, editing oracleprotocolclient.cpp
# alone would relink but not recompile, leaving a stale object (see
# AGENTS.md's note on this build tracking no header dependencies)
oracleclrchunks.$(OBJ): oracleprotocolclient.cpp

oracleclrchunks: oracleclrchunks.cpp oracleprotocolclient.cpp oracleclrchunks.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oracleclrchunks.$(OBJ) $(RUDIMENTSLIBS)

# oracleprotocolclient.cpp isn't compiled on its own - it's #include'd by
# the test's main, the same way asserts.cpp is.  the explicit dependency
# below is needed because the .cpp.$(OBJ) suffix rule only depends on
# oracleiterations0.cpp - without it, editing oracleprotocolclient.cpp
# alone would relink but not recompile, leaving a stale object (see
# AGENTS.md's note on this build tracking no header dependencies)
oracleiterations0.$(OBJ): oracleprotocolclient.cpp

oracleiterations0: oracleiterations0.cpp oracleprotocolclient.cpp oracleiterations0.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oracleiterations0.$(OBJ) $(RUDIMENTSLIBS)

# oracleprotocolclient.cpp isn't compiled on its own - it's #include'd by
# the test's main, the same way asserts.cpp is.  the explicit dependency
# below is needed because the .cpp.$(OBJ) suffix rule only depends on
# oraclebigchunksoff.cpp - without it, editing oracleprotocolclient.cpp
# alone would relink but not recompile, leaving a stale object (see
# AGENTS.md's note on this build tracking no header dependencies)
oraclebigchunksoff.$(OBJ): oracleprotocolclient.cpp

oraclebigchunksoff: oraclebigchunksoff.cpp oracleprotocolclient.cpp oraclebigchunksoff.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oraclebigchunksoff.$(OBJ) $(RUDIMENTSLIBS)

# oracleprotocolclient.cpp isn't compiled on its own - it's #include'd by
# the test's main, the same way asserts.cpp is.  the explicit dependency
# below is needed because the .cpp.$(OBJ) suffix rule only depends on
# oraclerefcursorreuse.cpp - without it, editing oracleprotocolclient.cpp
# alone would relink but not recompile, leaving a stale object (see
# AGENTS.md's note on this build tracking no header dependencies)
oraclerefcursorreuse.$(OBJ): oracleprotocolclient.cpp

oraclerefcursorreuse: oraclerefcursorreuse.cpp oracleprotocolclient.cpp oraclerefcursorreuse.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oraclerefcursorreuse.$(OBJ) $(RUDIMENTSLIBS)

# oracleprotocolclient.cpp isn't compiled on its own - it's #include'd by
# the test's main, the same way asserts.cpp is.  the explicit dependency
# below is needed because the .cpp.$(OBJ) suffix rule only depends on
# oraclesplitrequest.cpp - without it, editing oracleprotocolclient.cpp
# alone would relink but not recompile, leaving a stale object (see
# AGENTS.md's note on this build tracking no header dependencies)
oraclesplitrequest.$(OBJ): oracleprotocolclient.cpp

oraclesplitrequest: oraclesplitrequest.cpp oracleprotocolclient.cpp oraclesplitrequest.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oraclesplitrequest.$(OBJ) $(RUDIMENTSLIBS)

# oracleprotocolclient.cpp isn't compiled on its own - it's #include'd by
# the test's main, the same way asserts.cpp is.  the explicit dependency
# below is needed because the .cpp.$(OBJ) suffix rule only depends on
# oraclesplitquery3.cpp - without it, editing oracleprotocolclient.cpp
# alone would relink but not recompile, leaving a stale object (see
# AGENTS.md's note on this build tracking no header dependencies)
oraclesplitquery3.$(OBJ): oracleprotocolclient.cpp

oraclesplitquery3: oraclesplitquery3.cpp oracleprotocolclient.cpp oraclesplitquery3.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oraclesplitquery3.$(OBJ) $(RUDIMENTSLIBS)

# oracleprotocolclient.cpp isn't compiled on its own - it's #include'd by
# the test's main, the same way asserts.cpp is.  the explicit dependency
# below is needed because the .cpp.$(OBJ) suffix rule only depends on
# oraclesplitresponse.cpp - without it, editing oracleprotocolclient.cpp
# alone would relink but not recompile, leaving a stale object (see
# AGENTS.md's note on this build tracking no header dependencies)
oraclesplitresponse.$(OBJ): oracleprotocolclient.cpp

oraclesplitresponse: oraclesplitresponse.cpp oracleprotocolclient.cpp oraclesplitresponse.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oraclesplitresponse.$(OBJ) $(RUDIMENTSLIBS)

# oracleprotocolclient.cpp isn't compiled on its own - it's #include'd by
# the test's main, the same way asserts.cpp is.  the explicit dependency
# below is needed because the .cpp.$(OBJ) suffix rule only depends on
# oraclemaxdescriptors.cpp - without it, editing oracleprotocolclient.cpp
# alone would relink but not recompile, leaving a stale object (see
# AGENTS.md's note on this build tracking no header dependencies)
oraclemaxdescriptors.$(OBJ): oracleprotocolclient.cpp

oraclemaxdescriptors: oraclemaxdescriptors.cpp oracleprotocolclient.cpp oraclemaxdescriptors.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oraclemaxdescriptors.$(OBJ) $(RUDIMENTSLIBS)

# oracleprotocolclient.cpp isn't compiled on its own - it's #include'd by
# the test's main, the same way asserts.cpp is.  the explicit dependency
# below is needed because the .cpp.$(OBJ) suffix rule only depends on
# oraclemaxfetchrowcount.cpp - without it, editing oracleprotocolclient.cpp
# alone would relink but not recompile, leaving a stale object (see
# AGENTS.md's note on this build tracking no header dependencies)
oraclemaxfetchrowcount.$(OBJ): oracleprotocolclient.cpp

oraclemaxfetchrowcount: oraclemaxfetchrowcount.cpp oracleprotocolclient.cpp oraclemaxfetchrowcount.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oraclemaxfetchrowcount.$(OBJ) $(RUDIMENTSLIBS)

# oracleprotocolclient.cpp isn't compiled on its own - it's #include'd by
# the test's main, the same way asserts.cpp is.  the explicit dependency
# below is needed because the .cpp.$(OBJ) suffix rule only depends on
# oracletransaction.cpp - without it, editing oracleprotocolclient.cpp
# alone would relink but not recompile, leaving a stale object (see
# AGENTS.md's note on this build tracking no header dependencies)
oracletransaction.$(OBJ): oracleprotocolclient.cpp

oracletransaction: oracletransaction.cpp oracleprotocolclient.cpp oracletransaction.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oracletransaction.$(OBJ) $(RUDIMENTSLIBS)

# oracleprotocolclient.cpp isn't compiled on its own - it's #include'd by
# the test's main, the same way asserts.cpp is.  the explicit dependency
# below is needed because the .cpp.$(OBJ) suffix rule only depends on
# oraclereexecuteandfetch.cpp - without it, editing oracleprotocolclient.cpp
# alone would relink but not recompile, leaving a stale object (see
# AGENTS.md's note on this build tracking no header dependencies)
oraclereexecuteandfetch.$(OBJ): oracleprotocolclient.cpp

oraclereexecuteandfetch: oraclereexecuteandfetch.cpp oracleprotocolclient.cpp oraclereexecuteandfetch.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oraclereexecuteandfetch.$(OBJ) $(RUDIMENTSLIBS)

# oracleprotocolclient.cpp isn't compiled on its own - it's #include'd by
# the test's main, the same way asserts.cpp is.  the explicit dependency
# below is needed because the .cpp.$(OBJ) suffix rule only depends on
# oracleverifiernegotiation.cpp - without it, editing oracleprotocolclient.cpp
# alone would relink but not recompile, leaving a stale object (see
# AGENTS.md's note on this build tracking no header dependencies)
oracleverifiernegotiation.$(OBJ): oracleprotocolclient.cpp

oracleverifiernegotiation: oracleverifiernegotiation.cpp oracleprotocolclient.cpp oracleverifiernegotiation.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oracleverifiernegotiation.$(OBJ) $(RUDIMENTSLIBS)

# oracleprotocolclient.cpp isn't compiled on its own - it's #include'd by
# the test's main, the same way asserts.cpp is.  the explicit dependency
# below is needed because the .cpp.$(OBJ) suffix rule only depends on
# oracle9ibootstrap.cpp - without it, editing oracleprotocolclient.cpp
# alone would relink but not recompile, leaving a stale object (see
# AGENTS.md's note on this build tracking no header dependencies)
oracle9ibootstrap.$(OBJ): oracleprotocolclient.cpp

oracle9ibootstrap: oracle9ibootstrap.cpp oracleprotocolclient.cpp oracle9ibootstrap.$(OBJ)
	$(LTLINK) $(LINK) $(LDFLAGS) $(OUT)$@$(EXE) oracle9ibootstrap.$(OBJ) $(RUDIMENTSLIBS)

clean:
	$(RM) *.lo *.o *.obj *.class *.out1 *.out2 oci8$(EXE) oci7$(EXE) oci7describe$(EXE) oci7bind$(EXE) oci7transaction$(EXE) ociselect$(EXE) ociloginretry$(EXE) oracledescribeonly$(EXE) oracledescribe$(EXE) oraclemidfetchdescribe$(EXE) oraclelegacyfetch$(EXE) oracleclrchunks$(EXE) oracleiterations0$(EXE) oraclebigchunksoff$(EXE) oraclerefcursorreuse$(EXE) oraclesplitrequest$(EXE) oraclesplitquery3$(EXE) oraclesplitresponse$(EXE) oraclemaxdescriptors$(EXE) oraclemaxfetchrowcount$(EXE) oracletransaction$(EXE) oraclereexecuteandfetch$(EXE) oracleverifiernegotiation$(EXE) oracle9ibootstrap$(EXE) oracleutf8clob$(EXE) oracleinlinelob$(EXE) tnsnames.ora
	$(RMTREE) .libs

#!/bin/sh

# run with the build tree's programs and the sqlite connection module
#
# checks that sqlr-start -wait reports Instance is ready., and exits 0, for a
# sqlrclient listener with only a port next to a mysql listener with a port
# and a socket, and that it exits 1 when the instance never accepts client
# connections or its listener never starts (#11032), or when another process
# holds its port, even if a stale listening file names a running process
# (#11141), and that it finds a listener whose socket path is relative, when
# it runs from a directory other than / (#11142).  this doesn't go through
# test.sh.  it starts six instances of its own, from a config of its own, on
# ports from freeport and with a localstatedir of its own, so it can run
# beside a test.sh run
#
# takes about 35 seconds, nearly all of it the 30 second wait for the four
# instances that never are ready, which run at the same time

TESTDIR=`cd \`dirname $0\` && pwd`
BUILDDIR=`dirname $TESTDIR`
SQLRBINDIR=$BUILDDIR/src/server
MAKE=${MAKE:-make}

# the instance ids and the localstatedir stay short: the handoff socket's
# path has to fit in the 108 bytes of a unix socket address
READYID=sw1
FAILID=sw2
STALEID=sw3
HELDID=sw4
LEFTID=sw5
RELID=sw6

# stop the instances and remove everything this made
cleanup() {
	if ( test -n "$WORKDIR" -a -d "$WORKDIR" )
	then
		if ( test -f "$WORKDIR/test.conf" )
		then
			for id in $READYID $FAILID $STALEID $HELDID $LEFTID $RELID
			do
				$SQLRBINDIR/sqlr-stop $PATHOPTS -config $WORKDIR/test.conf -id $id > /dev/null 2>&1
			done
		fi
		rm -rf "$WORKDIR"
	fi
}

# report a failed check
fail() {
	echo "failed: $1"
	failures=`expr $failures + 1`
}

# prerequisites
if ( test ! -x "$TESTDIR/freeport" -o ! -x "$SQLRBINDIR/sqlr-start" )
then
	echo "freeport or sqlr-start is not built - run make in $BUILDDIR"
	exit 1
fi
if ( test ! -f "$BUILDDIR/src/connections/sqlrconnection_sqlite.la" -o ! -f "$BUILDDIR/src/protocols/sqlrprotocol_mysql.la" )
then
	echo "skipped: the sqlite connection or the mysql protocol was not built"
	exit 0
fi

# make a private work dir, and the modules and libraries to run out of
WORKDIR=`mktemp -d /tmp/sqlrsw.XXXXXX`
trap cleanup 0
trap "exit 1" 1 2 15
mkdir $WORKDIR/mods
( cd "$BUILDDIR" && $MAKE stagemodules STAGEDIR="$WORKDIR/mods" ) > $WORKDIR/stage.log 2>&1
if ( test "$?" -ne "0" )
then
	echo "make stagemodules failed:"
	cat $WORKDIR/stage.log
	exit 1
fi
LD_LIBRARY_PATH=$BUILDDIR/src/server/.libs:$BUILDDIR/src/util/.libs:$BUILDDIR/src/api/c++/.libs:$BUILDDIR/src/api/c/.libs${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}
export LD_LIBRARY_PATH
PATHOPTS="-libexecdir $WORKDIR/mods -bindir $SQLRBINDIR -localstatedir $WORKDIR/lsd"
mkdir $WORKDIR/lsd

# the socket path of the sixth instance, relative to /
RELSOCKET="${WORKDIR#/}/rel.socket"

# pick ports
set -- `$TESTDIR/freeport 2`
PORT1=$1
PORT2=$2
if ( test -z "$PORT1" -o -z "$PORT2" -o -n "$3" )
then
	echo "freeport did not return two ports: $*"
	exit 1
fi

# the first instance listens on a port with sqlrclient, and on a port and a
# socket with mysql.  the second logs in to a database in a directory that
# doesn't exist.  the third has a good database, but a stale listener pid file
# keeps its listener from starting.  the fourth has a good database, but the
# first instance holds its port.  the fifth is the same, but a listening file
# that a killed listener left behind names a process that is running.  the
# sixth has only a listener with a relative socket path, which the listener
# binds under /, since it detaches before it binds
cat > $WORKDIR/test.conf << EOF
<?xml version="1.0"?>
<instances>
	<instance id="$READYID" dbase="sqlite" connections="1">
		<listeners>
			<listener protocol="sqlrclient" port="$PORT1"/>
			<listener protocol="mysql" port="$PORT2" socket="$WORKDIR/mysql.socket"/>
		</listeners>
		<connections>
			<connection string="db=$WORKDIR/ready.db"/>
		</connections>
	</instance>
	<instance id="$FAILID" dbase="sqlite" connections="1">
		<listeners>
			<listener protocol="sqlrclient" socket="$WORKDIR/fail.socket"/>
		</listeners>
		<connections>
			<connection string="db=$WORKDIR/nodir/fail.db"/>
		</connections>
	</instance>
	<instance id="$STALEID" dbase="sqlite" connections="1">
		<listeners>
			<listener protocol="sqlrclient" socket="$WORKDIR/stale.socket"/>
		</listeners>
		<connections>
			<connection string="db=$WORKDIR/stale.db"/>
		</connections>
	</instance>
	<instance id="$HELDID" dbase="sqlite" connections="1">
		<listeners>
			<listener protocol="sqlrclient" port="$PORT1"/>
		</listeners>
		<connections>
			<connection string="db=$WORKDIR/held.db"/>
		</connections>
	</instance>
	<instance id="$LEFTID" dbase="sqlite" connections="1">
		<listeners>
			<listener protocol="sqlrclient" port="$PORT1"/>
		</listeners>
		<connections>
			<connection string="db=$WORKDIR/left.db"/>
		</connections>
	</instance>
	<instance id="$RELID" dbase="sqlite" connections="1">
		<listeners>
			<listener protocol="sqlrclient" socket="$RELSOCKET"/>
		</listeners>
		<connections>
			<connection string="db=$WORKDIR/rel.db"/>
		</connections>
	</instance>
</instances>
EOF

failures=0

# an instance that starts is ready
$SQLRBINDIR/sqlr-start $PATHOPTS -config $WORKDIR/test.conf -id $READYID -wait > $WORKDIR/ready.log 2>&1
status=$?
if ( test "$status" -ne "0" )
then
	fail "ready instance exited $status"
fi
if ( ! grep -q "Instance is ready." $WORKDIR/ready.log )
then
	fail "ready instance did not print Instance is ready."
fi

# make a listener pid file with the pid of a process that is gone
mkdir -p $WORKDIR/lsd/run/sqlrelay
sh -c "exit 0" &
deadpid=$!
wait $deadpid
if ( kill -0 $deadpid > /dev/null 2>&1 )
then
	echo "pid $deadpid is alive, can't make a stale pid file"
	exit 1
fi
echo $deadpid > $WORKDIR/lsd/run/sqlrelay/sqlr-listener-$STALEID.pid

# make a listening file that names a process that is running, this shell
echo $$ > $WORKDIR/lsd/run/sqlrelay/$LEFTID.listening

# an instance that can't log in to its database never is, an instance with a
# stale listener pid file never starts, and an instance whose port another
# process holds can't listen, whatever is left in its listening file.  start
# all four at once, so the 30 second waits overlap.  the instance with a
# relative socket path starts beside them, from a directory other than /
$SQLRBINDIR/sqlr-start $PATHOPTS -config $WORKDIR/test.conf -id $FAILID -wait > $WORKDIR/fail.log 2>&1 &
failpid=$!
$SQLRBINDIR/sqlr-start $PATHOPTS -config $WORKDIR/test.conf -id $STALEID -wait > $WORKDIR/stale.log 2>&1 &
stalepid=$!
$SQLRBINDIR/sqlr-start $PATHOPTS -config $WORKDIR/test.conf -id $HELDID -wait > $WORKDIR/held.log 2>&1 &
heldpid=$!
$SQLRBINDIR/sqlr-start $PATHOPTS -config $WORKDIR/test.conf -id $LEFTID -wait > $WORKDIR/left.log 2>&1 &
leftpid=$!
( cd $WORKDIR && $SQLRBINDIR/sqlr-start $PATHOPTS -config $WORKDIR/test.conf -id $RELID -wait > $WORKDIR/rel.log 2>&1 ) &
relpid=$!
wait $failpid
status=$?
if ( test "$status" -ne "1" )
then
	fail "unready instance exited $status"
fi
if ( grep -q "Instance is ready." $WORKDIR/fail.log )
then
	fail "unready instance printed Instance is ready."
fi
if ( ! grep -q "Instance is not accepting client connections yet." $WORKDIR/fail.log )
then
	fail "unready instance did not print Instance is not accepting client connections yet."
fi
wait $stalepid
status=$?
if ( test "$status" -ne "1" )
then
	fail "stale pid file instance exited $status"
fi
if ( grep -q "Instance is ready." $WORKDIR/stale.log )
then
	fail "stale pid file instance printed Instance is ready."
fi
if ( grep -q "not accepting" $WORKDIR/stale.log )
then
	fail "stale pid file instance printed not accepting"
fi
if ( ! grep -q "Instance failed to start." $WORKDIR/stale.log )
then
	fail "stale pid file instance did not print Instance failed to start."
fi
wait $heldpid
status=$?
if ( test "$status" -ne "1" )
then
	fail "held port instance exited $status"
fi
if ( grep -q "Instance is ready." $WORKDIR/held.log )
then
	fail "held port instance printed Instance is ready."
fi
if ( ! grep -q "Instance failed to start." $WORKDIR/held.log )
then
	fail "held port instance did not print Instance failed to start."
fi
if ( ! grep -q "Could not listen on" $WORKDIR/held.log )
then
	fail "held port instance did not print Could not listen on"
fi
wait $leftpid
status=$?
if ( test "$status" -ne "1" )
then
	fail "left listening file instance exited $status"
fi
if ( grep -q "Instance is ready." $WORKDIR/left.log )
then
	fail "left listening file instance printed Instance is ready."
fi
if ( ! grep -q "Instance failed to start." $WORKDIR/left.log )
then
	fail "left listening file instance did not print Instance failed to start."
fi
if ( ! grep -q "Could not listen on" $WORKDIR/left.log )
then
	fail "left listening file instance did not print Could not listen on"
fi
wait $relpid
status=$?
if ( test "$status" -ne "0" )
then
	fail "relative socket instance exited $status"
fi
if ( ! grep -q "Instance is ready." $WORKDIR/rel.log )
then
	fail "relative socket instance did not print Instance is ready."
fi
if ( grep -q "not accepting" $WORKDIR/rel.log )
then
	fail "relative socket instance printed not accepting"
fi

# show what the failed checks saw
if ( test "$failures" -ne "0" )
then
	cat $WORKDIR/ready.log $WORKDIR/fail.log $WORKDIR/stale.log $WORKDIR/held.log $WORKDIR/left.log $WORKDIR/rel.log
	echo "failed"
	exit 1
fi
echo "success"
exit 0

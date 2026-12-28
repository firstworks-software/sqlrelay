// Copyright (c) David Muse
// See the file COPYING for more information

#include <config.h>

#include <sqlrelay/sqlrclient.h>
#include <rudiments/bytestring.h>
#include <rudiments/linkedlist.h>
#include <rudiments/singlylinkedlist.h>
#include <rudiments/parameterstring.h>
#include <rudiments/charstring.h>
#include <rudiments/character.h>
#include <rudiments/environment.h>
#include <rudiments/datetime.h>
#include <rudiments/stdio.h>
#include <rudiments/error.h>
#ifndef HAVE_SQLGETPRIVATEPROFILESTRING
	#include <rudiments/inidom.h>
#endif
#if 0
	#define DEBUG_MESSAGES 1
	#define DEBUG_TO_FILE 1
	#ifdef _WIN32
		static const char debugfile[]="C:\\Tmp\\sqlrodbcdebug.txt";
	#else
		static const char debugfile[]="/tmp/sqlrodbcdebug.txt";
	#endif
#endif
#include <rudiments/debugprint.h>

// windows needs this (don't include for __CYGWIN__ though)
#ifdef _WIN32
	#include <windows.h>
#endif

// older unixodbc needs this
#if !defined(_WIN32) && \
	defined(RUDIMENTS_HAVE_LONG_LONG) && \
	!defined(HAVE_LONG_LONG)
	#define HAVE_LONG_LONG 1
#endif

#include <sql.h>
#include <sqlext.h>
#ifdef HAVE_ODBCINST_H
	#include <odbcinst.h>
#endif

#include <defines.h>

#ifndef SQL_NULL_DESC
	#define SQL_NULL_DESC 0
#endif

#ifdef _WIN64
	#undef SQLCOLATTRIBUTE_SQLLEN
	#define SQLCOLATTRIBUTE_SQLLEN 1
#endif

#ifdef _WIN32
	#ifdef _WIN64
	typedef SQLLEN * NUMERICATTRIBUTETYPE;
	#else
	typedef SQLPOINTER NUMERICATTRIBUTETYPE;
	#endif
#else
	#ifdef SQLCOLATTRIBUTE_SQLLEN
	typedef SQLLEN * NUMERICATTRIBUTETYPE;
	#else
	typedef SQLPOINTER NUMERICATTRIBUTETYPE;
	#endif
#endif

#ifndef HAVE_SQLROWSETSIZE
typedef SQLULEN SQLROWSETSIZE;
#endif

#define ODBC_INI "odbc.ini"

extern "C" {

static	uint16_t	stmtid=0;

struct CONN;

struct ENV {
	SQLINTEGER			odbcversion;
	singlylinkedlist<CONN *>	connlist;
	char				*error;
	int64_t				errn;
	char				sqlstate[6];
	SQLSMALLINT			sqlerrorindex;
};

struct STMT;

struct CONN {
	sqlrconnection			*con;
	ENV				*env;
	singlylinkedlist<STMT *>	stmtlist;
	char				*error;
	int64_t				errn;
	char				sqlstate[6];

	char				dsn[1024];

	char				server[1024];
	uint16_t			port;
	char				socket[1024];
	char				user[1024];
	char				password[1024];
	int32_t				retrytime;
	int32_t				tries;

	char				krb[4];
	char				krbservice[16];
	char				krbmech[128];
	char				krbflags[1024];

	char				tls[4];
	char				tlsversion[16];
	char				tlscert[1024];
	char				tlspassword[1024];
	char				tlsciphers[1024];
	char				tlsvalidate[1024];
	char				tlsca[1024];
	uint16_t			tlsdepth;

	char				debug[1024];

	char				columnnamecase[6];


	char				db[1024];
	uint64_t			resultsetbuffersize;
	bool				dontgetcolumninfo;
	bool				nullsasnulls;
	bool				lazyconnect;
	bool				mapdatetimetodate;
	bool				mapdatetotimestamp;
	bool				mapnewdatetotimestamp;

	char				bindvariabledelimiters[5];
	char				quoteescapes[8];

	SQLSMALLINT			sqlerrorindex;

	bool				setautocommiton;
	bool				setautocommitoff;

	bool				setisolationlevel;
	SQLUINTEGER			isolationleveltoset;

	SQLUINTEGER			attraccessmode;
	SQLUINTEGER			attrlogintimeout;
	SQLUINTEGER			attropttrace;
	char				attropttracefile[1024];
	char				attrtranslatedll[1024];
	SQLUINTEGER			attrtranslateoption;
	SQLUINTEGER			attrodbccursors;
	SQLPOINTER			attrquietmode;
	SQLUINTEGER			attrpacketsize;
	SQLUINTEGER			attrdisconnectbehavior;
	SQLPOINTER			attrenlistindtc;
	SQLPOINTER			attrenlistinxa;
	SQLUINTEGER			attrautoipd;
	SQLUINTEGER			attrasyncenable;
	char				attrcurrentcatalog[1024];
	SQLUINTEGER			attransiapp;
	SQLUINTEGER			attrresetconnection;
	SQLUINTEGER			attrasyncdbcfunctionsenable;
	SQLUINTEGER			attrdriverthreading;
	SQLPOINTER			attrdbcinfotoken;
};

struct rowdesc {
	STMT	*stmt;
};

struct paramdesc {
	STMT	*stmt;
};

struct FIELD {
	SQLSMALLINT	targettype;
	SQLPOINTER	targetvalue;
	SQLLEN		bufferlength;
	SQLLEN		*strlen_or_ind;
	void	print() {}
};

struct outputbind {
	SQLUSMALLINT	parameternumber;
	SQLSMALLINT	valuetype;
	SQLSMALLINT	parametertype;
	SQLULEN		lengthprecision;
	SQLSMALLINT	parameterscale;
	SQLPOINTER	parametervalue;
	SQLLEN		bufferlength;
	SQLLEN		*strlen_or_ind;
	void	print() {}
};

// SQLBindParameter input descriptor, stashed so SQLExecute can re-read
// the application buffer on each execute
struct inputbind {
	SQLUSMALLINT	parameternumber;
	SQLSMALLINT	valuetype;
	SQLSMALLINT	parametertype;
	SQLULEN		lengthprecision;
	SQLSMALLINT	parameterscale;
	SQLPOINTER	parametervalue;
	SQLLEN		bufferlength;
	SQLLEN		*strlen_or_ind;
	void	print() {}
};

struct diagrecord {
	char		*error;
	int64_t		errn;
	char		sqlstate[6];
	SQLLEN		rownumber;
	SQLINTEGER	columnnumber;
};

struct STMT {
	sqlrcursor				*cur;
	uint64_t				currentfetchrow;
	uint64_t				currentstartrow;
	uint64_t				currentgetdatarow;
	CONN					*conn;
	char					*name;
	char					*error;
	int64_t					errn;
	char					sqlstate[6];
	dictionary<int32_t, FIELD *>		fieldlist;
	rowdesc					*approwdesc;
	paramdesc				*appparamdesc;
	rowdesc					*improwdesc;
	paramdesc				*impparamdesc;
	dictionary<int32_t, char *>		inputbindstrings;
	dictionary<int32_t,inputbind *>		inputbinds;
	dictionary<int32_t,outputbind *>	outputbinds;
	dictionary<int32_t,outputbind *>	inputoutputbinds;
	SQLROWSETSIZE				*rowsfetchedptr;
	SQLUSMALLINT				*rowstatusptr;
	bool					executed;
	bool					executedbynumresultcols;
	SQLRETURN				executedbynumresultcolsresult;
	SQLULEN					rowbindtype;
	SQLSMALLINT				sqlerrorindex;
	diagrecord				*diagrecords;
	SQLSMALLINT				diagrecordcount;
	bool					nodata;
	bool					dataatexec;
	dictionary<SQLUSMALLINT,SQLPOINTER>	dataatexecdict;
	linkedlist<SQLUSMALLINT>		*dataatexeckeys;
	SQLCHAR					*dataatexecstatement;
	SQLINTEGER				dataatexecstatementlength;
	SQLUSMALLINT				putdatabind;
	bytebuffer				putdatabuffer;
	uint64_t				rowsetsize;
	uint64_t				rowarraysize;
	uint64_t				*coloffsets;
	SQLULEN					*paramsprocessed;
	SQLULEN					*parambindoffsetptr;
	SQLULEN					paramsetsize;
	SQLULEN					parambindtype;
	bool					arrayexecuted;
	uint64_t				arrayaffectedrows;
	SQLULEN					attrquerytimeout;
	SQLULEN					attrmaxrows;
	SQLULEN					attrnoscan;
	SQLULEN					attrmaxlength;
	SQLULEN					attrretrievedata;
	SQLULEN					attrkeysetsize;
	SQLULEN					attrenableautoipd;
	SQLUSMALLINT				*paramoperationptr;
	SQLUSMALLINT				*paramstatusptr;
	SQLULEN					*rowbindoffsetptr;
	SQLUSMALLINT				*rowoperationptr;
};

static SQLRETURN SQLR_SQLAllocHandle(SQLSMALLINT handletype,
					SQLHANDLE inputhandle,
					SQLHANDLE *outputhandle);

SQLRETURN SQL_API SQLAllocConnect(SQLHENV environmenthandle,
					SQLHDBC *connectionhandle) {
	debugFunction();
	return SQLR_SQLAllocHandle(SQL_HANDLE_DBC,
				(SQLHANDLE)environmenthandle,
				(SQLHANDLE *)connectionhandle);
}

SQLRETURN SQL_API SQLAllocEnv(SQLHENV *environmenthandle) {
	debugFunction();
	return SQLR_SQLAllocHandle(SQL_HANDLE_ENV,NULL,
				(SQLHANDLE *)environmenthandle);
}

static void SQLR_SetSqlState(char *dest, const char *sqlstate) {

	// a sqlstate is 5 characters plus a NULL.  copy it rather than
	// pointing at it - values from the client api point into the
	// connection's or cursor's own error state, which the next query
	// overwrites
	size_t	len=charstring::getLength(sqlstate);
	if (len>5) {
		len=5;
	}
	if (len) {
		charstring::copy(dest,sqlstate,len);
	}
	dest[len]='\0';
}

static void SQLR_ENVSetError(ENV *env, const char *error,
				int64_t errn, const char *sqlstate) {
	debugFunction();

	// set the error, convert NULL's to empty strings,
	// some apps have trouble with NULLS
	delete[] env->error;
	env->error=charstring::duplicate((error)?error:"");
	env->errn=errn;
	SQLR_SetSqlState(env->sqlstate,sqlstate);
	env->sqlerrorindex=1;
	debugPrintf("  error: %s\n",env->error);
	debugPrintf("  errn: %lld\n",env->errn);
	debugPrintf("  sqlstate: %s\n",env->sqlstate);
}

static void SQLR_ENVClearError(ENV *env) {
	debugFunction();
	SQLR_ENVSetError(env,NULL,0,"00000");
	env->sqlerrorindex=0;
}

static void SQLR_CONNSetError(CONN *conn, const char *error,
				int64_t errn, const char *sqlstate) {
	debugFunction();

	// set the error, convert NULL's to empty strings,
	// some apps have trouble with NULLS
	delete[] conn->error;
	conn->error=charstring::duplicate((error)?error:"");
	conn->errn=errn;
	SQLR_SetSqlState(conn->sqlstate,sqlstate);
	conn->sqlerrorindex=1;
	debugPrintf("  error: %s\n",conn->error);
	debugPrintf("  errn: %lld\n",conn->errn);
	debugPrintf("  sqlstate: %s\n",conn->sqlstate);
}

static void SQLR_ConnSetOptionalFeatureNotImplementedError(CONN *conn) {
	SQLR_CONNSetError(conn,
		"Optional feature not implemented",0,"HYC00");
}

static void SQLR_ConnSetOptionValueChangedError(CONN *conn) {
	SQLR_CONNSetError(conn,
		"Option value changed",0,"01S02");
}

static void SQLR_CONNClearError(CONN *conn) {
	debugFunction();
	SQLR_CONNSetError(conn,NULL,0,"00000");
	conn->sqlerrorindex=0;
	SQLR_ENVClearError(conn->env);
}

static void SQLR_STMTFreeDiagRecords(STMT *stmt) {
	for (SQLSMALLINT i=0; i<stmt->diagrecordcount; i++) {
		delete[] stmt->diagrecords[i].error;
	}
	delete[] stmt->diagrecords;
	stmt->diagrecords=NULL;
	stmt->diagrecordcount=0;
}

static void SQLR_STMTSetError(STMT *stmt, const char *error,
				int64_t errn, const char *sqlstate) {
	debugFunction();

	// this is the only record now
	SQLR_STMTFreeDiagRecords(stmt);

	// set the error, convert NULL's to empty strings,
	// some apps have trouble with NULLS
	delete[] stmt->error;
	stmt->error=charstring::duplicate((error)?error:"");
	stmt->errn=errn;
	SQLR_SetSqlState(stmt->sqlstate,sqlstate);
	stmt->sqlerrorindex=1;
	debugPrintf("  error: %s\n",stmt->error);
	debugPrintf("  errn: %lld\n",stmt->errn);
	debugPrintf("  sqlstate: %s\n",stmt->sqlstate);
}

static void SQLR_StmtSetInvalidAttributeError(STMT *stmt) {
	SQLR_STMTSetError(stmt,
		"Invalid attribute/option identifier",0,"HY092");
}

static void SQLR_StmtSetOptionalFeatureNotImplementedError(STMT *stmt) {
	SQLR_STMTSetError(stmt,
		"Optional feature not implemented",0,"HYC00");
}

static void SQLR_StmtSetOptionValueChangedError(STMT *stmt) {
	SQLR_STMTSetError(stmt,
		"Option value changed",0,"01S02");
}

static void SQLR_StmtSetDriverDoesNotSupportError(STMT *stmt) {
	SQLR_STMTSetError(stmt,
		"Driver does not support this function",0,"IM001");
}

static void SQLR_STMTClearError(STMT *stmt) {
	debugFunction();
	SQLR_STMTSetError(stmt,NULL,0,"00000");
	stmt->sqlerrorindex=0;
	SQLR_CONNClearError(stmt->conn);
}

static SQLRETURN SQLR_SQLAllocHandle(SQLSMALLINT handletype,
					SQLHANDLE inputhandle,
					SQLHANDLE *outputhandle) {
	debugFunction();

	switch (handletype) {
		case SQL_HANDLE_ENV:
			{
			debugPrintf("  handletype: SQL_HANDLE_ENV\n");
			if (outputhandle) {
				ENV	*env=new ENV;
				#if (ODBCVER >= 0x0300)
					env->odbcversion=SQL_OV_ODBC3;
				#else
					env->odbcversion=SQL_OV_ODBC2;
				#endif
				*outputhandle=(SQLHANDLE)env;
				env->error=NULL;
				SQLR_ENVClearError(env);
			}
			return SQL_SUCCESS;
			}
		case SQL_HANDLE_DBC:
			{
			debugPrintf("  handletype: SQL_HANDLE_DBC\n");
			ENV	*env=(ENV *)inputhandle;
			if (inputhandle==SQL_NULL_HENV || !env) {
				debugPrintf("  NULL env handle\n");
				if (outputhandle) {
					*outputhandle=SQL_NULL_HENV;
				}
				return SQL_INVALID_HANDLE;
			}
			if (outputhandle) {
				CONN	*conn=new CONN;
				conn->con=NULL;
				*outputhandle=(SQLHANDLE)conn;
				conn->env=env;
				conn->error=NULL;
				SQLR_CONNClearError(conn);
				env->connlist.append(conn);
				conn->setautocommiton=false;
				conn->setautocommitoff=false;
				conn->setisolationlevel=false;
				conn->mapdatetimetodate=false;
				conn->mapdatetotimestamp=false;
				conn->mapnewdatetotimestamp=false;
				conn->attraccessmode=SQL_MODE_READ_WRITE;
				conn->attrlogintimeout=0;
				conn->attropttrace=SQL_OPT_TRACE_OFF;
				conn->attropttracefile[0]='\0';
				conn->attrtranslatedll[0]='\0';
				conn->attrtranslateoption=0;
				conn->attrodbccursors=SQL_CUR_USE_DRIVER;
				conn->attrquietmode=NULL;
				conn->attrpacketsize=4096;
				#if defined(SQL_DB_DEFAULT)
				conn->attrdisconnectbehavior=SQL_DB_DEFAULT;
				#else
				conn->attrdisconnectbehavior=
							SQL_DB_RETURN_TO_POOL;
				#endif
				conn->attrenlistindtc=NULL;
				conn->attrenlistinxa=NULL;
				conn->attrautoipd=SQL_FALSE;
				conn->attrasyncenable=SQL_ASYNC_ENABLE_OFF;
				conn->attrcurrentcatalog[0]='\0';
				#if defined(SQL_AA_TRUE)
				conn->attransiapp=SQL_AA_TRUE;
				#else
				conn->attransiapp=1;
				#endif
				conn->attrresetconnection=0;
				#if defined(SQL_ASYNC_DBC_ENABLE_OFF)
				conn->attrasyncdbcfunctionsenable=
						SQL_ASYNC_DBC_ENABLE_OFF;
				#else
				conn->attrasyncdbcfunctionsenable=0;
				#endif
				// thread-safe per HDBC
				conn->attrdriverthreading=1;
				conn->attrdbcinfotoken=NULL;
			}
			return SQL_SUCCESS;
			}
		case SQL_HANDLE_STMT:
			{
			debugPrintf("  handletype: SQL_HANDLE_STMT\n");
			CONN	*conn=(CONN *)inputhandle;
			if (inputhandle==SQL_NULL_HANDLE ||
						!conn || !conn->con) {
				if (!conn) {
					debugPrintf("  NULL conn handle\n");
				} else {
					debugPrintf("  NULL conn->con "
								"handle\n");
				}
				if (outputhandle) {
					*outputhandle=SQL_NULL_HSTMT;
				}
				return SQL_INVALID_HANDLE;
			}
			if (outputhandle) {
				STMT	*stmt=new STMT;
				stmt->cur=new sqlrcursor(conn->con,true);
				*outputhandle=(SQLHANDLE)stmt;
				stmt->currentfetchrow=0;
				stmt->currentstartrow=0;
				stmt->currentgetdatarow=0;
				stmt->conn=conn;
				conn->stmtlist.append(stmt);
				stmt->name=NULL;
				stmt->error=NULL;
				stmt->diagrecords=NULL;
				stmt->diagrecordcount=0;
				SQLR_STMTClearError(stmt);
				stmt->improwdesc=new rowdesc;
				stmt->improwdesc->stmt=stmt;
				stmt->impparamdesc=new paramdesc;
				stmt->impparamdesc->stmt=stmt;
				stmt->approwdesc=stmt->improwdesc;
				stmt->appparamdesc=stmt->impparamdesc;
				stmt->rowsfetchedptr=NULL;
				stmt->rowstatusptr=NULL;
				stmt->executed=false;
				stmt->executedbynumresultcols=false;
				stmt->executedbynumresultcolsresult=SQL_SUCCESS;
				stmt->rowbindtype=SQL_BIND_BY_COLUMN;
				stmt->nodata=false;
				stmt->dataatexec=false;
				stmt->dataatexecdict.
					setTrackInsertionOrder(true);
				stmt->dataatexeckeys=NULL;
				stmt->dataatexecstatement=NULL;
				stmt->dataatexecstatementlength=0;
				stmt->putdatabind=0;
				stmt->putdatabuffer.clear();
				stmt->rowsetsize=conn->resultsetbuffersize;
				stmt->rowarraysize=conn->resultsetbuffersize;
				stmt->coloffsets=NULL;
				stmt->paramsprocessed=NULL;
				stmt->parambindoffsetptr=NULL;
				stmt->attrquerytimeout=0;
				stmt->attrmaxrows=0;
				stmt->attrnoscan=SQL_NOSCAN_OFF;
				stmt->attrmaxlength=0;
				stmt->attrretrievedata=SQL_RD_ON;
				stmt->attrkeysetsize=0;
				stmt->attrenableautoipd=SQL_TRUE;
				stmt->paramoperationptr=NULL;
				stmt->paramstatusptr=NULL;
				stmt->paramsetsize=1;
				stmt->parambindtype=0;
				stmt->arrayexecuted=false;
				stmt->arrayaffectedrows=0;
				stmt->rowbindoffsetptr=NULL;
				stmt->rowoperationptr=NULL;
				stmt->inputbindstrings.
					setManageArrayValues(true);
				stmt->fieldlist.setManageValues(true);
				stmt->inputbinds.setManageValues(true);
				stmt->outputbinds.setManageValues(true);
				stmt->inputoutputbinds.setManageValues(true);

				// set flags
				if (!charstring::compare(
					conn->columnnamecase,"upper")) {
					stmt->cur->upperCaseColumnNames();
				} else if (!charstring::compare(
					conn->columnnamecase,"lower")) {
					stmt->cur->lowerCaseColumnNames();
				}
				stmt->cur->lazyFetch();
				if (conn->dontgetcolumninfo) {
					stmt->cur->dontGetColumnInfo();
				} else {
					stmt->cur->getColumnInfo();
				}
				if (conn->nullsasnulls) {
					stmt->cur->getNullsAsNulls();
				} else {
					stmt->cur->getNullsAsEmptyStrings();
				}
			}
			return SQL_SUCCESS;
			}
		case SQL_HANDLE_DESC:
			{
			debugPrintf("  handletype: SQL_HANDLE_DESC\n");
			// explicit (application-allocated) descriptors are
			// not supported; implicit ones are exposed via the
			// SQL_ATTR_{APP,IMP}_{ROW,PARAM}_DESC stmt attributes
			CONN	*conn=(CONN *)inputhandle;
			if (inputhandle==SQL_NULL_HANDLE || !conn) {
				debugPrintf("  NULL conn handle\n");
				return SQL_INVALID_HANDLE;
			}
			SQLR_ConnSetOptionalFeatureNotImplementedError(conn);
			return SQL_ERROR;
			}
		default:
			debugPrintf("  invalid handletype: %d\n",handletype);
			break;
	}
	return SQL_ERROR;
}

SQLRETURN SQL_API SQLAllocHandleStd(SQLSMALLINT handletype,
					SQLHANDLE inputhandle,
					SQLHANDLE *outputhandle) {
	debugFunction();
	SQLRETURN	retval=SQLR_SQLAllocHandle(handletype,
							inputhandle,
							outputhandle);
	if (retval==SQL_SUCCESS && handletype==SQL_HANDLE_ENV) {
		#if (ODBCVER >= 0x0300)
		((ENV *)inputhandle)->odbcversion=SQL_OV_ODBC3;
		#endif
	}
	return retval;
}

SQLRETURN SQL_API SQLAllocHandle(SQLSMALLINT handletype,
					SQLHANDLE inputhandle,
					SQLHANDLE *outputhandle) {
	debugFunction();
	return SQLR_SQLAllocHandle(handletype,inputhandle,outputhandle);
}

SQLRETURN SQL_API SQLAllocStmt(SQLHDBC connectionhandle,
					SQLHSTMT *statementhandle) {
	debugFunction();
	return SQLR_SQLAllocHandle(SQL_HANDLE_STMT,
				(SQLHANDLE)connectionhandle,
				(SQLHANDLE *)statementhandle);
}

static SQLLEN SQLR_GetCColumnTypeSize(SQLSMALLINT targettype) {
	switch (targettype) {
		case SQL_C_BIT:
			return sizeof(byte_t);
		case SQL_C_SHORT:
		case SQL_C_SSHORT:
			return sizeof(SQLSMALLINT);
		case SQL_C_USHORT:
			return sizeof(SQLUSMALLINT);
		case SQL_C_TINYINT:
		case SQL_C_STINYINT:
			return sizeof(SQLCHAR);
		case SQL_C_UTINYINT:
			return sizeof(byte_t);
		case SQL_C_LONG:
		case SQL_C_SLONG:
			return sizeof(SQLINTEGER);
		case SQL_C_ULONG:
			return sizeof(SQLUINTEGER);
		case SQL_C_SBIGINT:
			return sizeof(SQLBIGINT);
		case SQL_C_UBIGINT:
			return sizeof(SQLUBIGINT);
		case SQL_C_FLOAT:
			return sizeof(SQLREAL);
		case SQL_C_DOUBLE:
			return sizeof(SQLDOUBLE);
		case SQL_C_NUMERIC:
			return sizeof(SQL_NUMERIC_STRUCT);
		case SQL_C_DATE:
		case SQL_C_TYPE_DATE:
			return sizeof(DATE_STRUCT);
		case SQL_C_TIME:
		case SQL_C_TYPE_TIME:
			return sizeof(TIME_STRUCT);
		case SQL_C_TIMESTAMP:
		case SQL_C_TYPE_TIMESTAMP:
			return sizeof(TIMESTAMP_STRUCT);
		case SQL_C_INTERVAL_YEAR:
		case SQL_C_INTERVAL_MONTH:
		case SQL_C_INTERVAL_DAY:
		case SQL_C_INTERVAL_HOUR:
		case SQL_C_INTERVAL_MINUTE:
		case SQL_C_INTERVAL_SECOND:
		case SQL_C_INTERVAL_YEAR_TO_MONTH:
		case SQL_C_INTERVAL_DAY_TO_HOUR:
		case SQL_C_INTERVAL_DAY_TO_MINUTE:
		case SQL_C_INTERVAL_DAY_TO_SECOND:
		case SQL_C_INTERVAL_HOUR_TO_MINUTE:
		case SQL_C_INTERVAL_HOUR_TO_SECOND:
		case SQL_C_INTERVAL_MINUTE_TO_SECOND:
			return sizeof(SQL_INTERVAL_STRUCT);
		case SQL_C_GUID:
			return 36;
		default:
			return 0;
	}
}

#ifdef DEBUG_MESSAGES
static const char *SQLR_GetCColumnTypeName(SQLSMALLINT targettype) {
	switch (targettype) {
		case SQL_C_CHAR:
			return "SQL_C_CHAR";
		case SQL_C_BIT:
			return "SQL_C_BIT";
		case SQL_C_SHORT:
			return "SQL_C_SHORT";
		case SQL_C_USHORT:
			return "SQL_C_USHORT";
		case SQL_C_SSHORT:
			return "SQL_C_SSHORT";
		case SQL_C_TINYINT:
			return "SQL_C_TINYINT";
		case SQL_C_UTINYINT:
			return "SQL_C_UTINYINT";
		case SQL_C_STINYINT:
			return "SQL_C_STINYINT";
		case SQL_C_LONG:
			return "SQL_C_LONG";
		case SQL_C_ULONG:
			return "SQL_C_ULONG";
		case SQL_C_SLONG:
			return "SQL_C_SLONG";
		case SQL_C_SBIGINT:
			return "SQL_C_SBIGINT";
		case SQL_C_UBIGINT:
			return "SQL_C_UBIGINT";
		case SQL_C_FLOAT:
			return "SQL_C_FLOAT";
		case SQL_C_DOUBLE:
			return "SQL_C_DOUBLE";
		case SQL_C_NUMERIC:
			return "SQL_C_NUMERIC";
		case SQL_C_DATE:
			return "SQL_C_DATE";
		case SQL_C_TYPE_DATE:
			return "SQL_C_TYPE_DATE";
		case SQL_C_TIME:
			return "SQL_C_TIME";
		case SQL_C_TYPE_TIME:
			return "SQL_C_TYPE_TIME";
		case SQL_C_TIMESTAMP:
			return "SQL_C_TIMESTAMP";
		case SQL_C_TYPE_TIMESTAMP:
			return "SQL_C_TYPE_TIMESTAMP";
		case SQL_C_INTERVAL_YEAR:
			return "SQL_C_INTERVAL_YEAR";
		case SQL_C_INTERVAL_MONTH:
			return "SQL_C_INTERVAL_MONTH";
		case SQL_C_INTERVAL_DAY:
			return "SQL_C_INTERVAL_DAY";
		case SQL_C_INTERVAL_HOUR:
			return "SQL_C_INTERVAL_HOUR";
		case SQL_C_INTERVAL_MINUTE:
			return "SQL_C_INTERVAL_MINUTE";
		case SQL_C_INTERVAL_SECOND:
			return "SQL_C_INTERVAL_SECOND";
		case SQL_C_INTERVAL_YEAR_TO_MONTH:
			return "SQL_C_INTERVAL_YEAR_TO_MONTH";
		case SQL_C_INTERVAL_DAY_TO_HOUR:
			return "SQL_C_INTERVAL_DAY_TO_HOUR";
		case SQL_C_INTERVAL_DAY_TO_MINUTE:
			return "SQL_C_INTERVAL_DAY_TO_MINUTE";
		case SQL_C_INTERVAL_DAY_TO_SECOND:
			return "SQL_C_INTERVAL_DAY_TO_SECOND";
		case SQL_C_INTERVAL_HOUR_TO_MINUTE:
			return "SQL_C_INTERVAL_HOUR_TO_MINUTE";
		case SQL_C_INTERVAL_HOUR_TO_SECOND:
			return "SQL_C_INTERVAL_HOUR_TO_SECOND";
		case SQL_C_INTERVAL_MINUTE_TO_SECOND:
			return "SQL_C_INTERVAL_MINUTE_TO_SECOND";
		case SQL_C_GUID:
			return "SQL_C_GUID";
		case SQL_C_DEFAULT:
			return "SQL_C_DEFAULT";
		default:
			return "unknown";
	}
}
#endif

SQLRETURN SQL_API SQLBindCol(SQLHSTMT statementhandle,
					SQLUSMALLINT columnnumber,
					SQLSMALLINT targettype,
					SQLPOINTER targetvalue,
					SQLLEN bufferlength,
					SQLLEN *strlen_or_ind) {
	debugFunction();
	debugPrintf("  columnnumber: %d\n",
				(int)columnnumber);
	debugPrintf("  targettype  : %s\n",
				SQLR_GetCColumnTypeName(targettype));

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	if (columnnumber<1) {
		debugPrintf("  invalid column: %d\n",columnnumber);
		SQLR_STMTSetError(stmt,NULL,0,"07009");
		return SQL_ERROR;
	}

	debugPrintf("  binding column\n");

	FIELD	*field=new FIELD;
	field->targettype=targettype;
	field->targetvalue=targetvalue;
	if (bufferlength) {
		field->bufferlength=bufferlength;
		debugPrintf("  bufferlength (supplied) : %lld\n",
					(uint64_t)bufferlength);
	} else {
		field->bufferlength=SQLR_GetCColumnTypeSize(targettype);
		debugPrintf("  bufferlength (from type): %lld\n",
					(uint64_t)field->bufferlength);
	}
	field->strlen_or_ind=strlen_or_ind;

	// Older rudiments leaks the old record that setValue() replaces.
	stmt->fieldlist.remove(columnnumber-1);
	stmt->fieldlist.setValue(columnnumber-1,field);

	return SQL_SUCCESS;
}

static SQLRETURN SQLR_SQLBindParameter(SQLHSTMT statementhandle,
					SQLUSMALLINT parameternumber,
					SQLSMALLINT inputoutputtype,
					SQLSMALLINT valuetype,
					SQLSMALLINT parametertype,
					SQLULEN lengthprecision,
					SQLSMALLINT parameterscale,
					SQLPOINTER parametervalue,
					SQLLEN bufferlength,
					SQLLEN *strlen_or_ind);

SQLRETURN SQL_API SQLBindParam(SQLHSTMT statementhandle,
					SQLUSMALLINT parameternumber,
					SQLSMALLINT valuetype,
					SQLSMALLINT parametertype,
					SQLULEN lengthprecision,
					SQLSMALLINT parameterscale,
					SQLPOINTER parametervalue,
					SQLLEN *strlen_or_ind) {
	debugFunction();
	return SQLR_SQLBindParameter(statementhandle,
					parameternumber,
					SQL_PARAM_INPUT,
					valuetype,
					parametertype,
					lengthprecision,
					parameterscale,
					parametervalue,
					0,
					strlen_or_ind);
}

static SQLRETURN SQLR_SQLCancelHandle(SQLSMALLINT handletype,
						SQLHANDLE handle) {
	debugFunction();

	if (handletype==SQL_HANDLE_ENV) {
		ENV	*env=(ENV *)handle;
		if (handle==SQL_NULL_HENV || !env) {
			debugPrintf("  NULL env handle\n");
			return SQL_INVALID_HANDLE;
		}
		SQLR_ENVSetError(env,
			"Invalid attribute/option identifier",0,"HY092");
	} else if (handletype==SQL_HANDLE_DBC) {
		CONN	*conn=(CONN *)handle;
		if (handle==SQL_NULL_HANDLE || !conn || !conn->con) {
			if (!conn) {
				debugPrintf("  NULL conn handle\n");
			} else {
				debugPrintf("  NULL conn->con handle\n");
			}
			return SQL_INVALID_HANDLE;
		}
		SQLR_CONNSetError(conn,
			"Driver does not support this function",0,"IM001");
	} else if (handletype==SQL_HANDLE_STMT) {
		STMT	*stmt=(STMT *)handle;
		if (handle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
			debugPrintf("  NULL stmt handle\n");
			return SQL_INVALID_HANDLE;
		}
		SQLR_StmtSetDriverDoesNotSupportError(stmt);
	}
	return SQL_ERROR;
}

SQLRETURN SQL_API SQLCancel(SQLHSTMT statementhandle) {
	debugFunction();
	return SQLR_SQLCancelHandle(SQL_HANDLE_STMT,(SQLHANDLE)statementhandle);
}

SQLRETURN SQL_API SQLCancelHandle(SQLSMALLINT handletype, SQLHANDLE handle) {
	debugFunction();
	return SQLR_SQLCancelHandle(handletype,handle);
}

static void SQLR_ResetParams(STMT *stmt) {
	debugFunction();

	stmt->cur->clearBinds();
	stmt->inputbindstrings.clear();
	stmt->inputbinds.clear();
	stmt->outputbinds.clear();
	stmt->inputoutputbinds.clear();
}

static SQLRETURN SQLR_SQLCloseCursor(SQLHSTMT statementhandle) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// Per the ODBC spec, closing a cursor doesn't affect parameter or
	// column bindings.  Don't reset params here.
	stmt->cur->closeResultSet();

	return SQL_SUCCESS;
}

SQLRETURN SQL_API SQLCloseCursor(SQLHSTMT statementhandle) {
	debugFunction();
	return SQLR_SQLCloseCursor(statementhandle);
}

static SQLSMALLINT SQLR_MapColumnType(CONN *conn,
					sqlrcursor *cur, uint32_t col) {
	const char	*ctype=cur->getColumnType(col);
	// postgresql spells an array type with a leading underscore
	// under typemangling=lookup; sqlrelay's own spelling appends
	// _ARRAY to the element type instead - normalize to that
	char		arraytypebuffer[64];
	if (ctype && ctype[0]=='_' &&
			charstring::getLength(ctype+1)<
					sizeof(arraytypebuffer)-6) {
		charstring::copy(arraytypebuffer,ctype+1);
		charstring::append(arraytypebuffer,"_ARRAY");
		ctype=arraytypebuffer;
	}
	if (!charstring::compareIgnoringCase(ctype,"UNKNOWN")) {
		return SQL_UNKNOWN_TYPE;
	}
	if (!charstring::compareIgnoringCase(ctype,"CHAR")) {
		return SQL_CHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"INT")) {
		return SQL_INTEGER;
	}
	if (!charstring::compareIgnoringCase(ctype,"SMALLINT")) {
		return SQL_SMALLINT;
	}
	if (!charstring::compareIgnoringCase(ctype,"TINYINT")) {
		return SQL_TINYINT;
	}
	if (!charstring::compareIgnoringCase(ctype,"MONEY")) {
		return SQL_CHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"DATETIME")) {
		// MySQL, for example, may use DATE for dates and
		// TIMESTAMP for datetimes.
		#if (ODBCVER >= 0x0300)
		return (conn && conn->mapdatetimetodate)?
					SQL_TYPE_DATE:SQL_TYPE_TIMESTAMP;
		#else
		return (conn && conn->mapdatetimetodate)?
					SQL_DATE:SQL_TIMESTAMP;
		#endif
	}
	if (!charstring::compareIgnoringCase(ctype,"NUMERIC")) {
		return SQL_NUMERIC;
	}
	if (!charstring::compareIgnoringCase(ctype,"DECIMAL")) {
		return SQL_DECIMAL;
	}
	if (!charstring::compareIgnoringCase(ctype,"SMALLDATETIME")) {
		#if (ODBCVER >= 0x0300)
		return SQL_TYPE_TIMESTAMP;
		#else
		return SQL_TIMESTAMP;
		#endif
	}
	if (!charstring::compareIgnoringCase(ctype,"SMALLMONEY")) {
		return SQL_CHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"IMAGE")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"BINARY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"BIT")) {
		return SQL_BIT;
	}
	if (!charstring::compareIgnoringCase(ctype,"REAL")) {
		return SQL_REAL;
	}
	if (!charstring::compareIgnoringCase(ctype,"FLOAT")) {
		return SQL_FLOAT;
	}
	if (!charstring::compareIgnoringCase(ctype,"TEXT")) {
		return SQL_LONGVARCHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"VARCHAR")) {
		return SQL_VARCHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"VARBINARY")) {
		return SQL_VARBINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"LONGCHAR")) {
		return SQL_CHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"LONGBINARY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"LONG")) {
		return SQL_CHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"ILLEGAL")) {
		return SQL_CHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"SENSITIVITY")) {
		return SQL_CHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"BOUNDARY")) {
		return SQL_CHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"VOID")) {
		return SQL_CHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"USHORT")) {
		return SQL_SMALLINT;
	}

	// added by lago
	if (!charstring::compareIgnoringCase(ctype,"UNDEFINED")) {
		return SQL_UNKNOWN_TYPE;
	}
	if (!charstring::compareIgnoringCase(ctype,"DOUBLE")) {
		return SQL_DOUBLE;
	}
	if (!charstring::compareIgnoringCase(ctype,"DATE")) {
		#if (ODBCVER >= 0x0300)
		return (conn && conn->mapdatetotimestamp)?
					SQL_TYPE_TIMESTAMP:SQL_TYPE_DATE;
		#else
		return (conn && conn->mapdatetotimestamp)?
					SQL_TIMESTAMP:SQL_DATE;
		#endif
	}
	if (!charstring::compareIgnoringCase(ctype,"TIME")) {
		#if (ODBCVER >= 0x0300)
		return SQL_TYPE_TIME;
		#else
		return SQL_TIME;
		#endif
	}
	if (!charstring::compareIgnoringCase(ctype,"TIMESTAMP")) {
		#if (ODBCVER >= 0x0300)
		return SQL_TYPE_TIMESTAMP;
		#else
		return SQL_TIMESTAMP;
		#endif
	}

	// added by msql
	if (!charstring::compareIgnoringCase(ctype,"UINT")) {
		return SQL_INTEGER;
	}
	if (!charstring::compareIgnoringCase(ctype,"LASTREAL")) {
		return SQL_REAL;
	}

	// added by mysql
	if (!charstring::compareIgnoringCase(ctype,"STRING")) {
		return SQL_CHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"VARSTRING")) {
		return SQL_VARCHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"LONGLONG")) {
		return SQL_BIGINT;
	}
	if (!charstring::compareIgnoringCase(ctype,"MEDIUMINT")) {
		return SQL_INTEGER;
	}
	if (!charstring::compareIgnoringCase(ctype,"YEAR")) {
		return SQL_SMALLINT;
	}
	if (!charstring::compareIgnoringCase(ctype,"NEWDATE")) {
		return (conn && conn->mapnewdatetotimestamp)?
					SQL_TIMESTAMP:SQL_DATE;
	}
	if (!charstring::compareIgnoringCase(ctype,"NULL")) {
		return SQL_CHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"ENUM")) {
		return SQL_CHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"SET")) {
		return SQL_CHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"TINYBLOB")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"MEDIUMBLOB")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"LONGBLOB")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"BLOB")) {
		return SQL_BINARY;
	}

	// added by oracle
	if (!charstring::compareIgnoringCase(ctype,"VARCHAR2")) {
		return SQL_VARCHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"NUMBER")) {
		return SQL_NUMERIC;
	}
	if (!charstring::compareIgnoringCase(ctype,"ROWID")) {
		return SQL_BIGINT;
	}
	if (!charstring::compareIgnoringCase(ctype,"RAW")) {
		return SQL_VARBINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"LONG_RAW")) {
		return SQL_LONGVARBINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"MLSLABEL")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"CLOB")) {
		return SQL_LONGVARCHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"BFILE")) {
		return SQL_LONGVARBINARY;
	}

	// added by odbc
	if (!charstring::compareIgnoringCase(ctype,"BIGINT")) {
		return SQL_BIGINT;
	}
	if (!charstring::compareIgnoringCase(ctype,"INTEGER")) {
		return SQL_INTEGER;
	}
	if (!charstring::compareIgnoringCase(ctype,"LONGVARBINARY")) {
		return SQL_LONGVARBINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"LONGVARCHAR")) {
		return SQL_LONGVARCHAR;
	}

	// added by db2
	if (!charstring::compareIgnoringCase(ctype,"GRAPHIC")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"VARGRAPHIC")) {
		return SQL_VARBINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"LONGVARGRAPHIC")) {
		return SQL_LONGVARBINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"DBCLOB")) {
		return SQL_LONGVARCHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"DATALINK")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"USER_DEFINED_TYPE")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"SHORT")) {
		return SQL_SMALLINT;
	}
	if (!charstring::compareIgnoringCase(ctype,"TINY")) {
		return SQL_TINYINT;
	}

	// added by firebird
	if (!charstring::compareIgnoringCase(ctype,"D_FLOAT")) {
		return SQL_DOUBLE;
	}
	if (!charstring::compareIgnoringCase(ctype,"ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"QUAD")) {
		return SQL_BIGINT;
	}
	if (!charstring::compareIgnoringCase(ctype,"INT64")) {
		return SQL_BIGINT;
	}
	if (!charstring::compareIgnoringCase(ctype,"DOUBLE PRECISION")) {
		return SQL_DOUBLE;
	}

	// added by postgresql
	if (!charstring::compareIgnoringCase(ctype,"BOOL")) {
		return SQL_CHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"BYTEA")) {
		return SQL_LONGVARBINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"NAME")) {
		return SQL_CHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"INT8")) {
		return SQL_BIGINT;
	}
	if (!charstring::compareIgnoringCase(ctype,"INT2")) {
		return SQL_SMALLINT;
	}
	if (!charstring::compareIgnoringCase(ctype,"INT2VECTOR")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"INT4")) {
		return SQL_INTEGER;
	}
	if (!charstring::compareIgnoringCase(ctype,"REGPROC")) {
		return SQL_BIGINT;
	}
	if (!charstring::compareIgnoringCase(ctype,"OID")) {
		return SQL_BIGINT;
	}
	if (!charstring::compareIgnoringCase(ctype,"TID")) {
		return SQL_BIGINT;
	}
	if (!charstring::compareIgnoringCase(ctype,"XID")) {
		return SQL_BIGINT;
	}
	if (!charstring::compareIgnoringCase(ctype,"CID")) {
		return SQL_BIGINT;
	}
	if (!charstring::compareIgnoringCase(ctype,"OIDVECTOR")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"SMGR")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"POINT")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"LSEG")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"PATH")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"BOX")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"POLYGON")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"LINE")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"LINE_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"FLOAT4")) {
		// float4 is single-precision (4-byte)
		return SQL_REAL;
	}
	if (!charstring::compareIgnoringCase(ctype,"FLOAT8")) {
		return SQL_DOUBLE;
	}
	if (!charstring::compareIgnoringCase(ctype,"ABSTIME")) {
		return SQL_INTEGER;
	}
	if (!charstring::compareIgnoringCase(ctype,"RELTIME")) {
		return SQL_INTEGER;
	}
	if (!charstring::compareIgnoringCase(ctype,"TINTERVAL")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"CIRCLE")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"CIRCLE_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"MONEY_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"MACADDR")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"INET")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"CIDR")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"BOOL_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"BYTEA_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"CHAR_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"NAME_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"INT2_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"INT2VECTOR_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"INT4_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"REGPROC_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"TEXT_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"OID_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"TID_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"XID_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"CID_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"OIDVECTOR_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"BPCHAR_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"VARCHAR_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"INT8_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"POINT_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"LSEG_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"PATH_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"BOX_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"FLOAT4_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"FLOAT8_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"ABSTIME_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"RELTIME_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"TINTERVAL_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"POLYGON_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"ACLITEM")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"ACLITEM_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"MACADDR_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"INET_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"CIDR_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"BPCHAR")) {
		return SQL_CHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"TIMESTAMP_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"DATE_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"TIME_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"TIMESTAMPTZ")) {
		return SQL_TIMESTAMP;
	}
	if (!charstring::compareIgnoringCase(ctype,"TIMESTAMPTZ_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"INTERVAL")) {
		return SQL_INTERVAL;
	}
	if (!charstring::compareIgnoringCase(ctype,"INTERVAL_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"NUMERIC_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"TIMETZ")) {
		return SQL_TIME;
	}
	if (!charstring::compareIgnoringCase(ctype,"TIMETZ_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"BIT_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"VARBIT")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"VARBIT_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"REFCURSOR")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"REFCURSOR_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"REGPROCEDURE")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"REGOPER")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"REGOPERATOR")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"REGCLASS")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"REGTYPE")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"REGPROCEDURE_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"REGOPER_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"REGOPERATOR_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"REGCLASS_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"REGTYPE_ARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"RECORD")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"CSTRING")) {
		return SQL_CHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"ANY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"ANYARRAY")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"TRIGGER")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"LANGUAGE_HANDLER")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"INTERNAL")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"OPAQUE")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"ANYELEMENT")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"PG_TYPE")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"PG_ATTRIBUTE")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"PG_PROC")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"PG_CLASS")) {
		return SQL_BINARY;
	}
	// none added by sqlite
	// added by sqlserver
	if (!charstring::compareIgnoringCase(ctype,"UBIGINT")) {
		return SQL_BIGINT;
	}
	if (!charstring::compareIgnoringCase(ctype,"UNIQUEIDENTIFIER")) {
		return SQL_BINARY;
	}
	// added by informix
	if (!charstring::compareIgnoringCase(ctype,"SMALLFLOAT")) {
		return SQL_FLOAT;
	}
	if (!charstring::compareIgnoringCase(ctype,"BYTE")) {
		return SQL_BINARY;
	}
	if (!charstring::compareIgnoringCase(ctype,"BOOLEAN")) {
		return SQL_CHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"LVARCHAR")) {
		return SQL_VARCHAR;
	}
	// also added by mysql
	if (!charstring::compareIgnoringCase(ctype,"TINYTEXT")) {
		return SQL_LONGVARCHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"MEDIUMTEXT")) {
		return SQL_LONGVARCHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"LONGTEXT")) {
		return SQL_LONGVARCHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"JSON")) {
		return SQL_LONGVARCHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"GEOMETRY")) {
		return SQL_BINARY;
	}
	// also added by oracle
	if (!charstring::compareIgnoringCase(ctype,"SDO_GEOMETRY")) {
		return SQL_BINARY;
	}
	// added by mssql
	if (!charstring::compareIgnoringCase(ctype,"NCHAR")) {
		#ifdef SQL_WCHAR
			return SQL_WCHAR;
		#else
			return SQL_CHAR;
		#endif
	}
	if (!charstring::compareIgnoringCase(ctype,"NVARCHAR")) {
		#ifdef SQL_WVARCHAR
			return SQL_WVARCHAR;
		#else
			return SQL_VARCHAR;
		#endif
	}
	if (!charstring::compareIgnoringCase(ctype,"NTEXT")) {
		#ifdef SQL_WLONGVARCHAR
			return SQL_WLONGVARCHAR;
		#else
			return SQL_LONGVARCHAR;
		#endif
	}
	if (!charstring::compareIgnoringCase(ctype,"XML")) {
		return SQL_LONGVARCHAR;
	}
	if (!charstring::compareIgnoringCase(ctype,"DATETIMEOFFSET")) {
		return SQL_TIMESTAMP;
	}
	return SQL_CHAR;
}

static SQLSMALLINT SQLR_MapCColumnType(CONN *conn,
					sqlrcursor *cur,
					uint32_t col,
					SQLLEN bufferlength) {
	switch (SQLR_MapColumnType(conn,cur,col)) {
		case SQL_UNKNOWN_TYPE:
			return SQL_C_CHAR;
		case SQL_CHAR:
			return SQL_C_CHAR;
		case SQL_NUMERIC:
			return SQL_C_CHAR;
		case SQL_DECIMAL:
			return SQL_C_CHAR;
		case SQL_INTEGER:
			return SQL_C_LONG;
		case SQL_SMALLINT:
			return SQL_C_SHORT;
		case SQL_FLOAT:
			return SQL_C_FLOAT;
		case SQL_REAL:
			return SQL_C_FLOAT;
		case SQL_DOUBLE:
			return SQL_C_DOUBLE;
		case SQL_DATE:
		// case SQL_DATETIME:
		// 	(ODBC 3 dup of SQL_DATE)
			if (bufferlength==sizeof(TIMESTAMP_STRUCT)) {
				return SQL_C_TIMESTAMP;
			}
			return SQL_C_DATE;
		case SQL_VARCHAR:
			return SQL_C_CHAR;
		case SQL_TYPE_DATE:
			return SQL_C_DATE;
		case SQL_TYPE_TIME:
			return SQL_C_TIME;
		case SQL_TYPE_TIMESTAMP:
			return SQL_C_TIMESTAMP;
		case SQL_TIME:
		// case SQL_INTERVAL:
		// 	(ODBC 3 dup of SQL_TIME)
			return SQL_C_TIME;
		case SQL_TIMESTAMP:
			return SQL_C_TIMESTAMP;
		case SQL_LONGVARCHAR:
			return SQL_C_CHAR;
		case SQL_BINARY:
			return SQL_C_BINARY;
		case SQL_VARBINARY:
			return SQL_C_BINARY;
		case SQL_LONGVARBINARY:
			return SQL_C_BINARY;
		case SQL_BIGINT:
			return SQL_C_SBIGINT;
		case SQL_TINYINT:
			return SQL_C_TINYINT;
		case SQL_BIT:
			return SQL_C_BIT;
		case SQL_GUID:
			return SQL_C_GUID;
	}
	return SQL_C_CHAR;
}

static SQLULEN SQLR_GetColumnSize(CONN *conn, sqlrcursor *cur, uint32_t col) {
	switch (SQLR_MapColumnType(conn,cur,col)) {
		case SQL_UNKNOWN_TYPE:
		case SQL_CHAR:
		case SQL_VARCHAR:
		case SQL_BINARY:
		case SQL_VARBINARY:
		#ifdef SQL_WCHAR
		case SQL_WCHAR:
		#endif
		#ifdef SQL_WVARCHAR
		case SQL_WVARCHAR:
		#endif
			{
			// FIXME: this really ought to be sorted out in the
			// connection code, rather than here.
			uint32_t	precision=cur->getColumnPrecision(col);
			uint32_t	length=cur->getColumnLength(col);
			uint32_t	size=(length>precision)?
							length:precision;
			// FIXME: is there a better fallback value?
			return (size)?size:32768;
			}
		case SQL_LONGVARCHAR:
		case SQL_LONGVARBINARY:
		#ifdef SQL_WLONGVARCHAR
		case SQL_WLONGVARCHAR:
		#endif
			{
			uint32_t	precision=cur->getColumnPrecision(col);
			uint32_t	length=cur->getColumnLength(col);
			uint32_t	size=(length>precision)?
							length:precision;
			// An unsized LOB column (eg. a postgresql bytea/text
			// with no declared length) has to report something;
			// 32768 made clients that size their LOB reads off
			// Column Size (eg. CA Harvest's hco, #10163) refuse
			// to read past it. Report the same effectively-
			// unbounded size Oracle/DataDirect drivers use for
			// BLOB/CLOB instead.
			return (size)?size:2147483647;
			}
		case SQL_TINYINT:
			return 3;
		case SQL_SMALLINT:
			return 5;
		case SQL_INTEGER:
			return 10;
		case SQL_BIGINT:
			{
			uint32_t	precision=cur->getColumnPrecision(col);
			return (precision)?precision:19;
			}
		case SQL_NUMERIC:
		case SQL_DECIMAL:
			{
			uint32_t	precision=cur->getColumnPrecision(col);
			if (precision) {
				return precision;
			}
			uint32_t	length=cur->getColumnLength(col);
			return (length)?length:32768;
			}
		case SQL_FLOAT:
			return 15;
		case SQL_REAL:
			return 7;
		case SQL_DOUBLE:
			return 15;
		case SQL_DATE:
		// case SQL_DATETIME:
		// 	(ODBC 3 dup of SQL_DATE)
		case SQL_TYPE_DATE:
			// yyyy-mm-dd
			return 10;
		case SQL_TIME:
		// case SQL_INTERVAL:
		// 	(ODBC 3 dup of SQL_TIME)
		case SQL_TYPE_TIME:
			{
			// hh:mm:ss.s+
			uint32_t	scale=cur->getColumnScale(col);
			return scale?(9+scale):8;
			}
		case SQL_TIMESTAMP:
		case SQL_TYPE_TIMESTAMP:
			{
			// yyyy-mm-dd hh:mm:ss.s+
			uint32_t	scale=cur->getColumnScale(col);
			return scale?(20+scale):19;
			}
		case SQL_BIT:
			return 1;
		case SQL_GUID:
			return 36;
	}
	return 0;
}

static SQLRETURN SQLR_SQLColAttribute(SQLHSTMT statementhandle,
					SQLUSMALLINT columnnumber,
					SQLUSMALLINT fieldidentifier,
					SQLPOINTER characterattribute,
					SQLSMALLINT bufferlength,
					SQLSMALLINT *stringlength,
					NUMERICATTRIBUTETYPE numericattribute) {
	debugFunction();
	debugPrintf("  columnnumber: %d\n",(int)columnnumber);
	debugPrintf("  bufferlength: %d\n",(int)bufferlength);

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// initialize the stringlength and buffer to safe return values
	// in case the app uses the result without checking the error code
	charstring::safeCopy((char *)characterattribute,bufferlength,"");
	if (stringlength) {
		*stringlength=0;
	}
	if (numericattribute) {
		// this will cause a problem if something smaller than 
		// SQLSMALLINT is passed in but nobody should be doing that
		*(SQLSMALLINT *)numericattribute=0;
	}

	// make sure we're attempting to get a valid column
	uint32_t	colcount=stmt->cur->colCount();
	if (columnnumber<1 || columnnumber>colcount) {
		debugPrintf("  invalid column: %d\n",columnnumber);
		SQLR_STMTSetError(stmt,NULL,0,"07009");
		return SQL_ERROR;
	}

	// get a zero-based version of the columnnumber
	uint32_t	col=columnnumber-1;

	switch (fieldidentifier) {
		case SQL_DESC_COUNT:
		case SQL_COLUMN_COUNT:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC/COLUMN_COUNT\n");
			*(SQLSMALLINT *)numericattribute=colcount;
			debugPrintf("  count: %lld\n",
				(int64_t)*(SQLSMALLINT *)numericattribute);
			break;
		case SQL_DESC_TYPE:
		//case SQL_DESC_CONCISE_TYPE:
		//	(dup of SQL_COLUMN_TYPE)
		case SQL_COLUMN_TYPE:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC_TYPE/"
					"SQL_DESC_CONCISE_TYPE/"
					"COLUMN_TYPE\n");
			*(SQLSMALLINT *)numericattribute=
					SQLR_MapColumnType(stmt->conn,
								stmt->cur,col);
			debugPrintf("  type: %lld\n",
				(int64_t)*(SQLSMALLINT *)numericattribute);
			break;
		case SQL_DESC_LENGTH:
		case SQL_DESC_OCTET_LENGTH:
		case SQL_COLUMN_LENGTH:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC_LENGTH/COLUMN_LENGTH/"
					"SQL_DESC_OCTET_LENGTH\n");
			*(SQLINTEGER *)numericattribute=
					SQLR_GetColumnSize(stmt->conn,
								stmt->cur,col);
			debugPrintf("  length: %lld\n",
				(int64_t)*(SQLSMALLINT *)numericattribute);
			break;
		case SQL_DESC_PRECISION:
		case SQL_COLUMN_PRECISION:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC/COLUMN_PRECISION\n");
			*(SQLSMALLINT *)numericattribute=
					stmt->cur->getColumnPrecision(col);
			debugPrintf("  precision: %lld\n",
				(int64_t)*(SQLSMALLINT *)numericattribute);
			break;
		case SQL_DESC_SCALE:
		case SQL_COLUMN_SCALE:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC/COLUMN_SCALE\n");
			*(SQLSMALLINT *)numericattribute=
					stmt->cur->getColumnScale(col);
			debugPrintf("  scale: %lld\n",
				(int64_t)*(SQLSMALLINT *)numericattribute);
			break;
		case SQL_DESC_NULLABLE:
		case SQL_COLUMN_NULLABLE:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC/COLUMN_NULLABLE\n");
			*(SQLSMALLINT *)numericattribute=
					(stmt->cur->getColumnIsNullable(col))?
						SQL_NULLABLE:SQL_NO_NULLS;
			debugPrintf("  nullable: %lld\n",
				(int64_t)*(SQLSMALLINT *)numericattribute);
			break;
		case SQL_DESC_NAME:
		case SQL_COLUMN_NAME:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC/COLUMN_NAME\n");
			{
			// SQL Relay doesn't know about column aliases,
			// just return the name.
			const char *name=stmt->cur->getColumnName(col);
			charstring::safeCopy((char *)characterattribute,
							bufferlength,name);
			debugPrintf("  name: \"%s\"\n",
					(const char *)characterattribute);
			if (stringlength) {
				*stringlength=charstring::getLength(name);
				debugPrintf("  length: %d\n",
						(int)*stringlength);
			} else {
				debugPrintf("  NULL stringlength "
						"(not copying out length)\n");
			}
			}
			break;
		case SQL_DESC_UNNAMED:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC_UNNAMED\n");
			if (!charstring::isNullOrEmpty(
					stmt->cur->getColumnName(col))) {
				*(SQLSMALLINT *)numericattribute=SQL_NAMED;
			} else {
				*(SQLSMALLINT *)numericattribute=SQL_UNNAMED;
			} 
			debugPrintf("  unnamed: %lld\n",
				(int64_t)*(SQLSMALLINT *)numericattribute);
			break;
		//case SQL_DESC_AUTO_UNIQUE_VALUE:
		//	(dup of SQL_COLUMN_AUTO_INCREMENT)
		case SQL_COLUMN_AUTO_INCREMENT:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC_AUTO_UNIQUE_VALUE/"
					"SQL_COLUMN_AUTO_INCREMENT\n");
			*(SQLINTEGER *)numericattribute=stmt->cur->
					getColumnIsAutoIncrement(col);
			debugPrintf("  auto-increment: %lld\n",
				(int64_t)*(SQLSMALLINT *)numericattribute);
			break;
		case SQL_DESC_BASE_COLUMN_NAME:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC_BASE_COLUMN_NAME\n");
			// SQL Relay doesn't know this, in particular, return
			// an empty string.
			charstring::safeCopy((char *)characterattribute,
							bufferlength,"");
			debugPrintf("  base column name: \"%s\"\n",
					(const char *)characterattribute);
			if (stringlength) {
				*stringlength=0;
				debugPrintf("  length: %d\n",
						(int)*stringlength);
			} else {
				debugPrintf("  NULL stringlength "
						"(not copying out length)\n");
			}
			break;
		case SQL_DESC_BASE_TABLE_NAME:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC_BASE_TABLE_NAME\n");
			// SQL Relay doesn't know this, return an empty string.
			charstring::safeCopy((char *)characterattribute,
							bufferlength,"");
			debugPrintf("  base table name: \"%s\"\n",
					(const char *)characterattribute);
			if (stringlength) {
				*stringlength=0;
				debugPrintf("  length: %d\n",
						(int)*stringlength);
			} else {
				debugPrintf("  NULL stringlength "
						"(not copying out length)\n");
			}
			break;
		//case SQL_DESC_CASE_SENSITIVE:
		//	(dup of SQL_COLUMN_CASE_SENSITIVE)
		case SQL_COLUMN_CASE_SENSITIVE:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC/COLUMN_CASE_SENSITIVE\n");
			// not supported, return true
			*(SQLSMALLINT *)numericattribute=SQL_TRUE;
			debugPrintf("  case sensitive: %lld\n",
				(int64_t)*(SQLSMALLINT *)numericattribute);
			break;
		//case SQL_DESC_CATALOG_NAME:
		//	(dup of SQL_COLUMN_QUALIFIER_NAME)
		case SQL_COLUMN_QUALIFIER_NAME:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC_CATALOG_NAME/"
					"SQL_COLUMN_QUALIFIER_NAME\n");
			// not supported, return empty string
			charstring::safeCopy((char *)characterattribute,
							bufferlength,"");
			debugPrintf("  column qualifier name: \"%s\"\n",
					(const char *)characterattribute);
			if (stringlength) {
				*stringlength=0;
				debugPrintf("  length: %d\n",
						(int)*stringlength);
			} else {
				debugPrintf("  NULL stringlength "
						"(not copying out length)\n");
			}
			break;
		//case SQL_DESC_DISPLAY_SIZE:
		//	(dup of SQL_COLUMN_DISPLAY_SIZE)
		case SQL_COLUMN_DISPLAY_SIZE:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC/COLUMN_DISPLAY_SIZE\n");
			*(SQLLEN *)numericattribute=stmt->cur->getLongest(col);
			debugPrintf("  display size: %lld\n",
				(int64_t)*(SQLSMALLINT *)numericattribute);
			break;
		//case SQL_DESC_FIXED_PREC_SCALE
		//	(dup of SQL_COLUMN_MONEY)
		case SQL_COLUMN_MONEY:
			{
			debugPrintf("  fieldidentifier: "
					"SQL_DESC_FIXED_PREC_SCALE/"
					"SQL_COLUMN_MONEY\n");
			const char	*type=stmt->cur->getColumnType(col);
			debugPrintf("  fixed prec scale: ");
			if (!charstring::compareIgnoringCase(
							type,"money") ||
				!charstring::compareIgnoringCase(
							type,"smallmoney")) {
				*(SQLSMALLINT *)numericattribute=SQL_TRUE;
				debugPrintf("  true\n");
			} else {
				*(SQLSMALLINT *)numericattribute=SQL_FALSE;
				debugPrintf("  false\n");
			}
			}
			break;
		//case SQL_DESC_LABEL
		//	(dup of SQL_COLUMN_LABEL)
		case SQL_COLUMN_LABEL:
			{
			debugPrintf("  fieldidentifier: "
					"SQL_DESC/COLUMN_LABEL\n");
			const char *name=stmt->cur->getColumnName(col);
			charstring::safeCopy((char *)characterattribute,
							bufferlength,name);
			debugPrintf("  label: \"%s\"\n",
					(const char *)characterattribute);
			if (stringlength) {
				*stringlength=charstring::getLength(name);
				debugPrintf("  length: %d\n",
						(int)*stringlength);
			} else {
				debugPrintf("  NULL stringlength "
						"(not copying out length)\n");
			}
			}
			break;
		case SQL_DESC_LITERAL_PREFIX:
			{
			debugPrintf("  fieldidentifier: "
					"SQL_DESC_LITERAL_PREFIX\n");
			// single-quote for char, 0x for binary
			SQLSMALLINT	type=SQLR_MapColumnType(stmt->conn,
								stmt->cur,col);
			if (type==SQL_CHAR ||
				type==SQL_VARCHAR ||
				type==SQL_LONGVARCHAR) {
				charstring::safeCopy((char *)characterattribute,
							bufferlength,"'");
				if (stringlength) {
					*stringlength=1;
				} else {
					debugPrintf("  NULL stringlength "
						"(not copying out length)\n");
				}
			} else if (type==SQL_BINARY ||
					type==SQL_VARBINARY ||
					type==SQL_LONGVARBINARY) {
				charstring::safeCopy((char *)characterattribute,
							bufferlength,"0x");
				if (stringlength) {
					*stringlength=2;
				} else {
					debugPrintf("  NULL stringlength "
						"(not copying out length)\n");
				}
			} else {
				charstring::safeCopy((char *)characterattribute,
							bufferlength,"");
				if (stringlength) {
					*stringlength=0;
				} else {
					debugPrintf("  NULL stringlength "
						"(not copying out length)\n");
				}
			}
			debugPrintf("  literal prefix: %s\n",
					(const char *)characterattribute);
			if (stringlength) {
				debugPrintf("  length: %d\n",
						(int)*stringlength);
			} else {
				debugPrintf("  NULL stringlength "
						"(not copying out length)\n");
			}
			}
			break;
		case SQL_DESC_LITERAL_SUFFIX:
			{
			debugPrintf("  fieldidentifier: "
					"SQL_DESC_LITERAL_SUFFIX\n");
			// single-quote for char
			SQLSMALLINT	type=SQLR_MapColumnType(stmt->conn,
								stmt->cur,col);
			if (type==SQL_CHAR ||
				type==SQL_VARCHAR ||
				type==SQL_LONGVARCHAR) {
				charstring::safeCopy((char *)characterattribute,
							bufferlength,"'");
				if (stringlength) {
					*stringlength=1;
				} else {
					debugPrintf("  NULL stringlength "
						"(not copying out length)\n");
				}
			} else {
				charstring::safeCopy((char *)characterattribute,
							bufferlength,"");
				if (stringlength) {
					*stringlength=0;
				} else {
					debugPrintf("  NULL stringlength "
						"(not copying out length)\n");
				}
			}
			debugPrintf("  literal prefix: %s\n",
					(const char *)characterattribute);
			if (stringlength) {
				debugPrintf("  length: %d\n",
						(int)*stringlength);
			} else {
				debugPrintf("  NULL stringlength "
						"(not copying out length)\n");
			}
			}
			break;
		case SQL_DESC_LOCAL_TYPE_NAME:
			{
			debugPrintf("  fieldidentifier: "
					"SQL_DESC_LOCAL_TYPE_NAME\n");
			const char *name=stmt->cur->getColumnType(col);
			charstring::safeCopy((char *)characterattribute,
							bufferlength,name);
			debugPrintf("  local type name: \"%s\"\n",
					(const char *)characterattribute);
			if (stringlength) {
				*stringlength=charstring::getLength(name);
				debugPrintf("  length: %d\n",
						(int)*stringlength);
			} else {
				debugPrintf("  NULL stringlength "
						"(not copying out length)\n");
			}
			}
			break;
		case SQL_DESC_NUM_PREC_RADIX:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC_NUM_PREC_RADIX\n");
			// FIXME: 2 for approximate numeric types,
			// 10 for exact numeric types, 0 otherwise
			*(SQLINTEGER *)numericattribute=0;
			debugPrintf("  num prec radix: %lld\n",
				(int64_t)*(SQLSMALLINT *)numericattribute);
			break;
		//case SQL_DESC_SCHEMA_NAME
		//	(dup of SQL_COLUMN_OWNER_NAME)
		case SQL_COLUMN_OWNER_NAME:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC_SCHEMA_NAME/"
					"SQL_COLUMN_OWNER_NAME\n");
			// SQL Relay doesn't know this, return an empty string.
			charstring::safeCopy((char *)characterattribute,
							bufferlength,"");
			debugPrintf("  owner name: \"%s\"\n",
					(const char *)characterattribute);
			if (stringlength) {
				*stringlength=0;
				debugPrintf("  length: %d\n",
						(int)*stringlength);
			} else {
				debugPrintf("  NULL stringlength "
						"(not copying out length)\n");
			}
			break;
		//case SQL_DESC_SEARCHABLE
		//	(dup of SQL_COLUMN_SEARCHABLE)
		case SQL_COLUMN_SEARCHABLE:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC/COLUMN_SEARCHABLE\n");
			// not supported, return searchable
			*(SQLINTEGER *)numericattribute=SQL_SEARCHABLE;
			debugPrintf("  updatable: SQL_SEARCHABLE\n");
			break;
		//case SQL_DESC_TYPE_NAME
		//	(dup of SQL_COLUMN_TYPE_NAME)
		case SQL_COLUMN_TYPE_NAME:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC/COLUMN_TYPE_NAME\n");
			{
			debugPrintf("  fieldidentifier: "
					"SQL_DESC_LOCAL_TYPE_NAME\n");
			const char *name=stmt->cur->getColumnType(col);
			charstring::safeCopy((char *)characterattribute,
							bufferlength,name);
			debugPrintf("  type name: \"%s\"\n",
					(const char *)characterattribute);
			if (stringlength) {
				*stringlength=charstring::getLength(name);
				debugPrintf("  length: %d\n",
						(int)*stringlength);
			} else {
				debugPrintf("  NULL stringlength "
						"(not copying out length)\n");
			}
			}
			break;
		//case SQL_DESC_TABLE_NAME
		//	(dup of SQL_COLUMN_TABLE_NAME)
		case SQL_COLUMN_TABLE_NAME:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC/COLUMN_TABLE_NAME\n");
			// not supported, return an empty string
			charstring::safeCopy((char *)characterattribute,
							bufferlength,"");
			debugPrintf("  table name: \"%s\"\n",
					(const char *)characterattribute);
			if (stringlength) {
				*stringlength=0;
				debugPrintf("  length: %d\n",
						(int)*stringlength);
			} else {
				debugPrintf("  NULL stringlength "
						"(not copying out length)\n");
			}
			break;
		//case SQL_DESC_UNSIGNED
		//	(dup of SQL_COLUMN_UNSIGNED)
		case SQL_COLUMN_UNSIGNED:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC/COLUMN_UNSIGNED\n");
			*(SQLSMALLINT *)numericattribute=
					stmt->cur->getColumnIsUnsigned(col);
			debugPrintf("  unsigned: %lld\n",
				(int64_t)*(SQLSMALLINT *)numericattribute);
			break;
		//case SQL_DESC_UPDATABLE
		//	(dup of SQL_COLUMN_UPDATABLE)
		case SQL_COLUMN_UPDATABLE:
			debugPrintf("  fieldidentifier: "
					"SQL_DESC/COLUMN_UPDATEABLE\n");
			// not supported, return unknown
			*(SQLINTEGER *)numericattribute=
					SQL_ATTR_READWRITE_UNKNOWN;
			debugPrintf("  updatable: SQL_ATTR_READWRITE_UNKNOWN\n");
			break;
		#if (ODBCVER < 0x0300)
		case SQL_COLUMN_DRIVER_START:
			debugPrintf("  fieldidentifier: "
					"SQL_COLUMN_DRIVER_START\n");
			// not supported, return 0
			*(SQLINTEGER *)numericattribute=0;
			debugPrintf("  driver start: %lld\n",
				(int64_t)*(SQLSMALLINT *)numericattribute);
			break;
		#endif
		default:
			debugPrintf("  invalid valuetype\n");
			return SQL_ERROR;
	}

	return SQL_SUCCESS;
}

SQLRETURN SQL_API SQLColAttribute(SQLHSTMT statementhandle,
					SQLUSMALLINT columnnumber,
					SQLUSMALLINT fieldidentifier,
					SQLPOINTER characterattribute,
					SQLSMALLINT bufferlength,
					SQLSMALLINT *stringlength,
					NUMERICATTRIBUTETYPE numericattribute) {
	debugFunction();
	return SQLR_SQLColAttribute(statementhandle,
					columnnumber,
					fieldidentifier,
					characterattribute,
					bufferlength,
					stringlength,
					numericattribute);
}

static void SQLR_BuildObjectName(stringbuffer *object,
				SQLCHAR *catalogname,
				SQLSMALLINT namelength1,
				SQLCHAR *schemaname,
				SQLSMALLINT namelength2,
				SQLCHAR *objectname,
				SQLSMALLINT namelength3) {
	debugFunction();

	// FIXME: I suspect I'll be revisiting this in the future...
	//
	// Databases disagree about the definition of catalog and schema.
	// Some dbs don't have the concept of a schema.
	// In some databases, the terms are interchangeable.
	//
	// It's possible for an app to accidentally pass in the same name for
	// catalog and schema, intending to only have specified one or the
	// other.
	//
	// The workaround here is: if the catalog and schema are the same,
	// don't include the schema in the name.
	//
	// Unfortunately, there are probably cases where the catalog and
	// schema are legitimately the same and the app means to pass them
	// both.  I'll bet that I'll be revisiting this code someday.

	// FIXME: some apps pass schema.object as the object name.  Arguably,
	// this should be caught.

	// FIXME: oracle needs schema.object@catalog instead of
	// catalog.schema.object

	if (namelength1) {
		if (namelength1==SQL_NTS) {
			debugPrintf("  catalog: %s\n",catalogname);
			object->append(catalogname);
		} else {
			debugPrintf("  catalog: %.*s\n",
					namelength1,catalogname);
			object->append(catalogname,namelength1);
		}
	}

	if (namelength2) {

		if (namelength2!=namelength1 ||
			charstring::compare((char *)schemaname,
						(char *)catalogname,
						namelength1)) {

			if (object->getSize()) {
				object->append('.');
			}
			if (namelength2==SQL_NTS) {
				debugPrintf("  schema: %s\n",schemaname);
				object->append(schemaname);
			} else {
				debugPrintf("  schema: %.*s\n",
						namelength2,schemaname);
				object->append(schemaname,namelength2);
			}
		} else {
			if (namelength2==SQL_NTS) {
				debugPrintf("  schema: %s (ignored)\n",
						schemaname);
			} else {
				debugPrintf("  schema: %.*s (ignored)\n",
						namelength2,schemaname);
			}
		}
	}

	if (namelength3) {
		if (object->getSize()) {
			object->append('.');
		}
		if (namelength3==SQL_NTS) {
			debugPrintf("  object: %s\n",objectname);
			object->append(objectname);
		} else {
			debugPrintf("  object: %.*s\n",
					namelength3,objectname);
			object->append(objectname,namelength3);
		}
	}
}

SQLRETURN SQL_API SQLColumns(SQLHSTMT statementhandle,
					SQLCHAR *catalogname,
					SQLSMALLINT namelength1,
					SQLCHAR *schemaname,
					SQLSMALLINT namelength2,
					SQLCHAR *tablename,
					SQLSMALLINT namelength3,
					SQLCHAR *columnname,
					SQLSMALLINT namelength4) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// FIXME: this code treats xxxname as a search pattern in all cases
	// xxxname is a case-insensitive search pattern if:
	// * SQL_ODBC_VERSION is SQL_OV_ODBC3
	// * SQL_ATTR_METADATA_ID is SQL_FALSE
	// otherwise it's a case-insensitive literal

	stringbuffer	table;
	SQLR_BuildObjectName(&table,catalogname,namelength1,
					schemaname,namelength2,
					tablename,namelength3);

	if (namelength4==SQL_NTS) {
		namelength4=charstring::getLength((const char *)columnname);
	}
	char	*columns=charstring::duplicate(
				(const char *)columnname,namelength4);
	if (!charstring::compare(columns,"%")) {
		delete[] columns;
		columns=NULL;
	}

	debugPrintf("  table: %s\n",table.getString());
	debugPrintf("  columns: %s\n",(columns)?columns:"");

	// reinit row indices
	stmt->currentfetchrow=0;
	stmt->currentstartrow=0;
	stmt->currentgetdatarow=0;

	// clear the error
	SQLR_STMTClearError(stmt);

	SQLRETURN	retval=
		(stmt->cur->getColumnList(table.getString(),columns,
						SQLRCLIENTLISTFORMAT_ODBC))?
						SQL_SUCCESS:SQL_ERROR;
	delete[] columns;

	// the statement has been executed
	stmt->executed=true;
	stmt->nodata=false;

	debugPrintf("  %s\n",(retval==SQL_SUCCESS)?"success":"error");

	// handle errors
	if (retval!=SQL_SUCCESS) {
		SQLR_STMTSetError(stmt,stmt->cur->errorMessage(),
					stmt->cur->errorNumber(),
					stmt->cur->errorSqlState());
	}
	return retval;
}

#ifndef HAVE_SQLGETPRIVATEPROFILESTRING
static int SQLGetPrivateProfileString(const char *section,
					const char *entry,
					const char *def,
					char *retbuffer,
					int retbufferlen,
					const char *filename) {

	// fudge the filename
	if (!charstring::compare(filename,"odbc.ini")) {
		filename="/etc/odbc.ini";
	}
	
	// parse the file
	inidom	i;
	if (!i.parseFile(filename)) {
		return 0;
	}

	// init the value to the default
	const char	*value=def;

	// attempt to get the actual value
	domnode	*d=i.getRootNode()->
			getFirstTagChild("s","v",section)->
			getFirstTagChild("k","k",entry);
	if (!d->isNullNode()) {
		value=d->getAttributeValue("v");
	}

	// copy out the value
	charstring::safeCopy(retbuffer,retbufferlen,value);

	// return number of characters copied oud
	int	len=(int)charstring::getLength(value)+1;
	return (retbufferlen>len)?len:retbufferlen;
}
#endif

static bool SQLR_SetIsolationLevel(SQLHDBC connectionhandle,
					SQLUINTEGER isolevel) {
	debugFunction();

	CONN	*conn=(CONN *)connectionhandle;
	switch (isolevel) {
		case SQL_TXN_READ_COMMITTED:
			return conn->con->setIsolationLevel(
				"SQL_TXN_READ_COMMITTED",
				SQLRCLIENTISOLATIONLEVELFORMAT_ODBC);
		case SQL_TXN_READ_UNCOMMITTED:
			return conn->con->setIsolationLevel(
				"SQL_TXN_READ_UNCOMMITTED",
				SQLRCLIENTISOLATIONLEVELFORMAT_ODBC);
		case SQL_TXN_REPEATABLE_READ:
			return conn->con->setIsolationLevel(
				"SQL_TXN_REPEATABLE_READ",
				SQLRCLIENTISOLATIONLEVELFORMAT_ODBC);
		case SQL_TXN_SERIALIZABLE:
			return conn->con->setIsolationLevel(
				"SQL_TXN_SERIALIZABLE",
				SQLRCLIENTISOLATIONLEVELFORMAT_ODBC);
		default:
			// should generate an error on the backend
			return conn->con->setIsolationLevel("",
				SQLRCLIENTISOLATIONLEVELFORMAT_ODBC);
	};
}

static bool SQLR_GetIsolationLevel(SQLHDBC connectionhandle,
					SQLUINTEGER *isolevel) {
	debugFunction();

	CONN	*conn=(CONN *)connectionhandle;
	const char	*ilstr=conn->con->getIsolationLevel(
				SQLRCLIENTISOLATIONLEVELFORMAT_ODBC);
	if (!charstring::compare(ilstr,"SQL_TXN_READ_COMMITTED")) {
		*isolevel=SQL_TXN_READ_COMMITTED;
		return true;
	} else if (!charstring::compare(ilstr,"SQL_TXN_READ_UNCOMMITTED")) {
		*isolevel=SQL_TXN_READ_UNCOMMITTED;
		return true;
	} else if (!charstring::compare(ilstr,"SQL_TXN_REPEATABLE_READ")) {
		*isolevel=SQL_TXN_REPEATABLE_READ;
		return true;
	} else if (!charstring::compare(ilstr,"SQL_TXN_SERIALIZABLE")) {
		*isolevel=SQL_TXN_SERIALIZABLE;
		return true;
	}
	return false;
}

static SQLRETURN SQLR_SQLConnect(SQLHDBC connectionhandle,
					parameterstring *connparams,
					SQLCHAR *dsn,
					SQLSMALLINT dsnlength,
					SQLCHAR *user,
					SQLSMALLINT userlength,
					SQLCHAR *password,
					SQLSMALLINT passwordlength) {
	debugFunction();

	CONN	*conn=(CONN *)connectionhandle;
	if (connectionhandle==SQL_NULL_HANDLE || !conn) {
		debugPrintf("  NULL conn handle\n");
		return SQL_INVALID_HANDLE;
	}

	// copy the dsn, sometimes it's not NULL-terminated
	if (dsnlength==SQL_NTS) {
		dsnlength=charstring::getLength((const char *)dsn);
	}
	if ((size_t)dsnlength>=sizeof(conn->dsn)) {
		dsnlength=sizeof(conn->dsn)-1;
	}
	charstring::safeCopy(conn->dsn,sizeof(conn->dsn),
					(const char *)dsn,dsnlength);
	conn->dsn[dsnlength]='\0';

	// get data from dsn...
	// FIXME: If the dsn is an empty string then SQLGetPrivateProfileString
	// will fetch the first matching fields it can find from any DSN
	// FIXME: parameter names should be case insensitive
	// FIXME: parameter names should support brackets
	SQLGetPrivateProfileString((const char *)conn->dsn,"Server","",
					conn->server,sizeof(conn->server),
					ODBC_INI);
	char	portbuf[6];
	SQLGetPrivateProfileString((const char *)conn->dsn,"Port","",
					portbuf,sizeof(portbuf),
					ODBC_INI);
	conn->port=(uint16_t)charstring::convertToUnsignedInteger(portbuf);
	SQLGetPrivateProfileString((const char *)conn->dsn,"Socket","",
					conn->socket,sizeof(conn->socket),
					ODBC_INI);
	if (!charstring::isNullOrEmpty((const char *)user)) {
		if (userlength==SQL_NTS) {
			userlength=charstring::getLength((const char *)user);
		}
		if ((size_t)userlength>=sizeof(conn->user)) {
			userlength=sizeof(conn->user)-1;
		}
		charstring::safeCopy(conn->user,sizeof(conn->user),
					(const char *)user,userlength);
		conn->user[userlength]='\0';
	} else {
		SQLGetPrivateProfileString((const char *)conn->dsn,
						"User","",
						conn->user,
						sizeof(conn->user),
						ODBC_INI);
	}
	parameterstring	pstr;
	if (!charstring::isNullOrEmpty((const char *)password)) {
		if (passwordlength==SQL_NTS) {
			passwordlength=charstring::getLength(
					(const char *)password);
		}
	} else {
		// SQLGetPrivateProfileString doesn't appear to be able to
		// extract Passwords on all platforms.
		pstr.parse(conn->dsn);
		password=(SQLCHAR *)pstr.getValue("Password");
		passwordlength=charstring::getLength((const char *)password);
	}
	if ((size_t)passwordlength>=sizeof(conn->password)) {
		passwordlength=sizeof(conn->password)-1;
	}
	charstring::safeCopy(conn->password,sizeof(conn->password),
				(const char *)password,passwordlength);
	conn->password[passwordlength]='\0';
	char	retrytimebuf[11];
	SQLGetPrivateProfileString((const char *)conn->dsn,"RetryTime","0",
					retrytimebuf,sizeof(retrytimebuf),
					ODBC_INI);
	conn->retrytime=(int32_t)charstring::convertToInteger(retrytimebuf);
	char	triesbuf[6];
	SQLGetPrivateProfileString((const char *)conn->dsn,"Tries","1",
					triesbuf,sizeof(triesbuf),
					ODBC_INI);
	conn->tries=(int32_t)charstring::convertToInteger(triesbuf);

	// krb options
	SQLGetPrivateProfileString((const char *)conn->dsn,"Krb","0",
					conn->krb,sizeof(conn->krb),
					ODBC_INI);
	SQLGetPrivateProfileString((const char *)conn->dsn,"Krbservice","",
					conn->krbservice,
					sizeof(conn->krbservice),
					ODBC_INI);
	SQLGetPrivateProfileString((const char *)conn->dsn,"Krbmech","",
					conn->krbmech,
					sizeof(conn->krbmech),
					ODBC_INI);
	SQLGetPrivateProfileString((const char *)conn->dsn,"Krbflags","",
					conn->krbflags,
					sizeof(conn->krbflags),
					ODBC_INI);

	// tls options
	SQLGetPrivateProfileString((const char *)conn->dsn,"Tls","0",
					conn->tls,sizeof(conn->tls),
					ODBC_INI);
	SQLGetPrivateProfileString((const char *)conn->dsn,"Tlsversion","",
					conn->tlsversion,
					sizeof(conn->tlsversion),
					ODBC_INI);
	SQLGetPrivateProfileString((const char *)conn->dsn,"Tlscert","",
					conn->tlscert,
					sizeof(conn->tlscert),
					ODBC_INI);
	SQLGetPrivateProfileString((const char *)conn->dsn,"Tlspassword","",
					conn->tlspassword,
					sizeof(conn->tlspassword),
					ODBC_INI);
	SQLGetPrivateProfileString((const char *)conn->dsn,"Tlsciphers","",
					conn->tlsciphers,
					sizeof(conn->tlsciphers),
					ODBC_INI);
	SQLGetPrivateProfileString((const char *)conn->dsn,"Tlsvalidate","",
					conn->tlsvalidate,
					sizeof(conn->tlsvalidate),
					ODBC_INI);
	SQLGetPrivateProfileString((const char *)conn->dsn,"Tlsca","",
					conn->tlsca,
					sizeof(conn->tlsca),
					ODBC_INI);
	char	tlsdepthbuf[6];
	SQLGetPrivateProfileString((const char *)conn->dsn,"Tlsdepth","",
					tlsdepthbuf,
					sizeof(tlsdepthbuf),
					ODBC_INI);
	conn->tlsdepth=(uint16_t)charstring::convertToUnsignedInteger(
								tlsdepthbuf);

	// db
	SQLGetPrivateProfileString((const char *)conn->dsn,"Db","",
					conn->db,sizeof(conn->db),
					ODBC_INI);

	// flags
	SQLGetPrivateProfileString((const char *)conn->dsn,"Debug","0",
					conn->debug,
					sizeof(conn->debug),
					ODBC_INI);
	SQLGetPrivateProfileString((const char *)conn->dsn,
					"ColumnNameCase","mixed",
					conn->columnnamecase,
					sizeof(conn->columnnamecase),
					ODBC_INI);
	char	resultsetbuffersizebuf[21];
	SQLGetPrivateProfileString((const char *)conn->dsn,
					"ResultSetBufferSize","0",
					resultsetbuffersizebuf,
					sizeof(resultsetbuffersizebuf),
					ODBC_INI);
	conn->resultsetbuffersize=
		(uint64_t)charstring::convertToInteger(resultsetbuffersizebuf);
	char	dontgetcolumninfobuf[6];
	SQLGetPrivateProfileString((const char *)conn->dsn,
					"DontGetColumnInfo","no",
					dontgetcolumninfobuf,
					sizeof(dontgetcolumninfobuf),
					ODBC_INI);
	conn->dontgetcolumninfo=charstring::isYes(dontgetcolumninfobuf);
	char	nullsasnullsbuf[6];
	SQLGetPrivateProfileString((const char *)conn->dsn,
					"NullsAsNulls","no",
					nullsasnullsbuf,
					sizeof(nullsasnullsbuf),
					ODBC_INI);
	conn->nullsasnulls=charstring::isYes(nullsasnullsbuf);
	char	lazyconnectbuf[6];
	SQLGetPrivateProfileString((const char *)conn->dsn,
					"LazyConnect","yes",
					lazyconnectbuf,
					sizeof(lazyconnectbuf),
					ODBC_INI);
	conn->lazyconnect=!charstring::isNo(lazyconnectbuf);
	char	autocommitbuf[9];
	SQLGetPrivateProfileString((const char *)conn->dsn,
					"AutoCommit","",
					autocommitbuf,
					sizeof(autocommitbuf),
					ODBC_INI);
	char	mapdatetimetodatebuf[6];
	SQLGetPrivateProfileString((const char *)conn->dsn,
					"MapDateTimeToDate","no",
					mapdatetimetodatebuf,
					sizeof(mapdatetimetodatebuf),
					ODBC_INI);
	conn->mapdatetimetodate=charstring::isYes(mapdatetimetodatebuf);
	char	mapdatetotimestampbuf[6];
	SQLGetPrivateProfileString((const char *)conn->dsn,
					"MapDateToTimeStamp","no",
					mapdatetotimestampbuf,
					sizeof(mapdatetotimestampbuf),
					ODBC_INI);
	conn->mapdatetotimestamp=charstring::isYes(mapdatetotimestampbuf);
	char	mapnewdatetotimestampbuf[6];
	SQLGetPrivateProfileString((const char *)conn->dsn,
					"MapNewDateToTimeStamp","no",
					mapnewdatetotimestampbuf,
					sizeof(mapnewdatetotimestampbuf),
					ODBC_INI);
	conn->mapnewdatetotimestamp=
			charstring::isYes(mapnewdatetotimestampbuf);

	// bind variable delimiters
	SQLGetPrivateProfileString((const char *)conn->dsn,
					"BindVariableDelimiters","?:@$",
					conn->bindvariabledelimiters,
					sizeof(conn->bindvariabledelimiters),
					ODBC_INI);

	// quote escape characters, left empty/unset unless the dsn
	// specifies it, so the client's own default is used otherwise
	SQLGetPrivateProfileString((const char *)conn->dsn,
					"QuoteEscapes","",
					conn->quoteescapes,
					sizeof(conn->quoteescapes),
					ODBC_INI);

	// override dsn values with values passed in via the connectstring
	if (connparams!=NULL) {
		const char	*connserver=connparams->getValue("Server");
		if (connserver!=NULL) {
			charstring::safeCopy(conn->server,
						sizeof(conn->server),
						connserver);
		}
		const char	*connport=connparams->getValue("Port");
		if (connport!=NULL) {
			conn->port=(uint16_t)
				charstring::convertToUnsignedInteger(connport);
		}
		const char	*connsocket=connparams->getValue("Socket");
		if (connsocket!=NULL) {
			charstring::safeCopy(conn->socket,
						sizeof(conn->socket),
						connsocket);
		}
		const char	*connretrytime=
				connparams->getValue("RetryTime");
		if (connretrytime!=NULL) {
			conn->retrytime=(int32_t)
				charstring::convertToInteger(connretrytime);
		}
		const char	*conntries=connparams->getValue("Tries");
		if (conntries!=NULL) {
			conn->tries=(int32_t)charstring::convertToInteger(
								conntries);
		}

		// krb options
		const char	*connkrb=connparams->getValue("Krb");
		if (connkrb!=NULL) {
			charstring::safeCopy(conn->krb,
						sizeof(conn->krb),
						connkrb);
		}
		const char	*connkrbservice=
				connparams->getValue("Krbservice");
		if (connkrbservice!=NULL) {
			charstring::safeCopy(conn->krbservice,
						sizeof(conn->krbservice),
						connkrbservice);
		}
		const char	*connkrbmech=connparams->getValue("Krbmech");
		if (connkrbmech!=NULL) {
			charstring::safeCopy(conn->krbmech,
						sizeof(conn->krbmech),
						connkrbmech);
		}
		const char	*connkrbflags=connparams->getValue("Krbflags");
		if (connkrbflags!=NULL) {
			charstring::safeCopy(conn->krbflags,
						sizeof(conn->krbflags),
						connkrbflags);
		}

		// tls options
		const char	*conntls=connparams->getValue("Tls");
		if (conntls!=NULL) {
			charstring::safeCopy(conn->tls,
						sizeof(conn->tls),
						conntls);
		}
		const char	*conntlsversion=
				connparams->getValue("Tlsversion");
		if (conntlsversion!=NULL) {
			charstring::safeCopy(conn->tlsversion,
						sizeof(conn->tlsversion),
						conntlsversion);
		}
		const char	*conntlscert=connparams->getValue("Tlscert");
		if (conntlscert!=NULL) {
			charstring::safeCopy(conn->tlscert,
						sizeof(conn->tlscert),
						conntlscert);
		}
		const char	*conntlspassword=
				connparams->getValue("Tlspassword");
		if (conntlspassword!=NULL) {
			charstring::safeCopy(conn->tlspassword,
						sizeof(conn->tlspassword),
						conntlspassword);
		}
		const char	*conntlsciphers=
				connparams->getValue("Tlsciphers");
		if (conntlsciphers!=NULL) {
			charstring::safeCopy(conn->tlsciphers,
						sizeof(conn->tlsciphers),
						conntlsciphers);
		}
		const char	*conntlsvalidate=
				connparams->getValue("Tlsvalidate");
		if (conntlsvalidate!=NULL) {
			charstring::safeCopy(conn->tlsvalidate,
						sizeof(conn->tlsvalidate),
						conntlsvalidate);
		}
		const char	*conntlsca=connparams->getValue("Tlsca");
		if (conntlsca!=NULL) {
			charstring::safeCopy(conn->tlsca,
						sizeof(conn->tlsca),
						conntlsca);
		}
		const char	*conntlsdepth=connparams->getValue("Tlsdepth");
		if (conntlsdepth!=NULL) {
			conn->tlsdepth=(uint16_t)
				charstring::convertToUnsignedInteger(
							conntlsdepth);
		}

		// db
		const char	*conn_db=connparams->getValue("Db");
		if (conn_db!=NULL) {
			charstring::safeCopy(conn->db,sizeof(conn->db),conn_db);
		}

		// flags
		const char	*conndebug=connparams->getValue("Debug");
		if (conndebug!=NULL) {
			charstring::safeCopy(conn->debug,
						sizeof(conn->debug),
						conndebug);
		}
		const char	*conncolumnnamecase=
				connparams->getValue("ColumnNameCase");
		if (conncolumnnamecase!=NULL) {
			charstring::safeCopy(conn->columnnamecase,
						sizeof(conn->columnnamecase),
						conncolumnnamecase);
		}
		const char	*connresultsetbuffersize=
				connparams->getValue("ResultSetBufferSize");
		if (connresultsetbuffersize!=NULL) {
			conn->resultsetbuffersize=(uint64_t)
				charstring::convertToInteger(
						connresultsetbuffersize);
		}
		const char	*conndontgetcolumninfo=
				connparams->getValue("DontGetColumnInfo");
		if (conndontgetcolumninfo!=NULL) {
			conn->dontgetcolumninfo=
				charstring::isYes(conndontgetcolumninfo);
		}
		const char	*connnullsasnulls=
				connparams->getValue("NullsAsNulls");
		if (connnullsasnulls!=NULL) {
			conn->nullsasnulls=charstring::isYes(connnullsasnulls);
		}
		const char	*connlazyconnect=
				connparams->getValue("LazyConnect");
		if (connlazyconnect!=NULL) {
			conn->lazyconnect=!charstring::isNo(connlazyconnect);
		}
		const char	*connautocommit=
				connparams->getValue("AutoCommit");
		if (connautocommit!=NULL) {
			charstring::safeCopy(autocommitbuf,
						sizeof(autocommitbuf),
						connautocommit);
		}
		const char	*connmapdatetimetodate=
				connparams->getValue("MapDateTimeToDate");
		if (connmapdatetimetodate!=NULL) {
			conn->mapdatetimetodate=
				charstring::isYes(connmapdatetimetodate);
		}
		const char	*connmapdatetotimestamp=
				connparams->getValue("MapDateToTimeStamp");
		if (connmapdatetotimestamp!=NULL) {
			conn->mapdatetotimestamp=
				charstring::isYes(connmapdatetotimestamp);
		}
		const char	*connmapnewdatetotimestamp=
				connparams->getValue("MapNewDateToTimeStamp");
		if (connmapnewdatetotimestamp!=NULL) {
			conn->mapnewdatetotimestamp=
				charstring::isYes(connmapnewdatetotimestamp);
		}

		// bind variable delimiters
		const char	*conn_bindvariabledelimiters=
				connparams->getValue("BindVariableDelimiters");
		if (conn_bindvariabledelimiters!=NULL) {
			charstring::safeCopy(conn->bindvariabledelimiters,
					sizeof(conn->bindvariabledelimiters),
					conn_bindvariabledelimiters);
		}
		const char	*conn_quoteescapes=
				connparams->getValue("QuoteEscapes");
		if (conn_quoteescapes!=NULL) {
			charstring::safeCopy(conn->quoteescapes,
					sizeof(conn->quoteescapes),
					conn_quoteescapes);
		}
	}

	// * "yes" - autocommit on
	// * "no" - autocommit off
	// * "backend" - whatever the backend does, overriding anything
	//               set by SQLSetConnectAttr prior to connect
	// * "" (or unset) - whatever was set by SQLSetConnectAttr prior to
	//                   connect, or on - the ODBC default - if nothing
	//                   was set
	if (charstring::isYes(autocommitbuf)) {
		conn->setautocommiton=true;
		conn->setautocommitoff=false;
	} else if (charstring::isNo(autocommitbuf)) {
		conn->setautocommiton=false;
		conn->setautocommitoff=true;
	} else if (!charstring::compareIgnoringCase(autocommitbuf,"backend")) {
		conn->setautocommiton=false;
		conn->setautocommitoff=false;
	}

	debugPrintf("  DSN: %s\n",conn->dsn);
	debugPrintf("  DSN Length: %d\n",dsnlength);
	debugPrintf("  Server: %s\n",conn->server);
	debugPrintf("  Port: %d\n",(int)conn->port);
	debugPrintf("  Socket: %s\n",conn->socket);
	debugPrintf("  User: %s\n",conn->user);
	debugPrintf("  Password: %s\n",conn->password);
	debugPrintf("  RetryTime: %d\n",(int)conn->retrytime);
	debugPrintf("  Tries: %d\n",(int)conn->tries);
	debugPrintf("  Krb: %s\n",conn->krb);
	debugPrintf("  Krbservice: %s\n",conn->krbservice);
	debugPrintf("  Krbmech: %s\n",conn->krbmech);
	debugPrintf("  Krbflags: %s\n",conn->krbflags);
	debugPrintf("  Tls: %s\n",conn->tls);
	debugPrintf("  Tlsversion: %s\n",conn->tlsversion);
	debugPrintf("  Tlscert: %s\n",conn->tlscert);
	debugPrintf("  Tlspassword: %s\n",conn->tlspassword);
	debugPrintf("  Tlsciphers: %s\n",conn->tlsciphers);
	debugPrintf("  Tlsvalidate: %s\n",conn->tlsvalidate);
	debugPrintf("  Tlsca: %s\n",conn->tlsca);
	debugPrintf("  Tlsdepth: %d\n",conn->tlsdepth);
	debugPrintf("  Db: %s\n",conn->db);
	debugPrintf("  Debug: %s\n",conn->debug);
	debugPrintf("  ColumnNameCase: %s\n",conn->columnnamecase);
	debugPrintf("  ResultSetBufferSize: %lld\n",conn->resultsetbuffersize);
	debugPrintf("  DontGetColumnInfo: %d\n",conn->dontgetcolumninfo);
	debugPrintf("  NullsAsNulls: %d\n",conn->nullsasnulls);
	debugPrintf("  LazyConnect: %d\n",conn->lazyconnect);
	debugPrintf("  AutoCommit: %s\n",
		(charstring::isNullOrEmpty(autocommitbuf))?
						"(unset)":autocommitbuf);
	debugPrintf("  MapDateTimeToDate: %d\n",conn->mapdatetimetodate);
	debugPrintf("  MapDateToTimeStamp: %d\n",conn->mapdatetotimestamp);
	debugPrintf("  MapNewDateToTimeStamp: %d\n",
					conn->mapnewdatetotimestamp);
	debugPrintf("  BindVariableDelimiters: %s\n",
					conn->bindvariabledelimiters);
	debugPrintf("  QuoteEscapes: %s\n",
		(charstring::isNullOrEmpty(conn->quoteescapes))?
					"(unset)":conn->quoteescapes);

	// create connection
	conn->con=new sqlrconnection(conn->server,
					conn->port,
					conn->socket,
					conn->user,
					conn->password,
					conn->retrytime,
					conn->tries,
					true);

	SQLRETURN	success=SQL_SUCCESS;

	// enable debug
	if (charstring::isYes(conn->debug)) {
		conn->con->debugOn();
	} else if (!charstring::isNo(conn->debug) &&
			!charstring::isNullOrEmpty(conn->debug)) {
		conn->con->setDebugFile(conn->debug);
		conn->con->debugOn();
	}

	#ifdef DEBUG_MESSAGES
	conn->con->debugOn();
	#endif

	// ODBC wants the implicit transaction model.
	//
	// If this fails, don't fail the entire connection.
	if (conn->con->setTransactionModel("implicit")) {
		debugPrintf("  Set Transaction Model Implicit: success\n");
	} else {
		SQLR_CONNSetError(conn,
			conn->con->errorMessage(),
			conn->con->errorNumber(),
			conn->con->errorSqlState());
		debugPrintf("  Set Transaction Model Implicit: failed\n");
		success=SQL_SUCCESS_WITH_INFO;
	}

	// The implicit transaction model turns autocommit off, but the ODBC
	// spec says that SQL_ATTR_AUTOCOMMIT defaults to SQL_AUTOCOMMIT_ON.
	// So, if nothing asked for a specific autocommit state - neither a
	// SQLSetConnectAttr call before this function nor the DSN's
	// AutoCommit key - then turn autocommit back on, rather than leaving
	// the app in a transaction that it never began and might never
	// commit.
	if (!conn->setautocommiton && !conn->setautocommitoff &&
			charstring::isNullOrEmpty(autocommitbuf)) {
		conn->setautocommiton=true;
	}

	// Set autocommit on/off per the flag that was set when the conn
	// was created, or by a call to SQLSetConnectAttr before this
	// function.
	//
	// If this fails, don't fail the entire connection.
	if (conn->setautocommiton) {
		if (conn->con->autoCommitOn()) {
			debugPrintf("  Set Auto-Commit On: success\n");
		} else {
			SQLR_CONNSetError(conn,
				conn->con->errorMessage(),
				conn->con->errorNumber(),
				conn->con->errorSqlState());
			debugPrintf("  Set Auto-Commit On: failed\n");
			success=SQL_SUCCESS_WITH_INFO;
		}
		conn->setautocommiton=false;
	}
	if (conn->setautocommitoff) {
		if (conn->con->autoCommitOff()) {
			debugPrintf("  Set Auto-Commit Off: success\n");
		} else {
			SQLR_CONNSetError(conn,
				conn->con->errorMessage(),
				conn->con->errorNumber(),
				conn->con->errorSqlState());
			debugPrintf("  Set Auto-Commit Off: failed\n");
			success=SQL_SUCCESS_WITH_INFO;
		}
		conn->setautocommitoff=false;
	}

	// set isolation level
	if (conn->setisolationlevel) {
		if (SQLR_SetIsolationLevel(connectionhandle,
						conn->isolationleveltoset)) {
			debugPrintf("  Set Isolation Level: success\n");
		} else {
			SQLR_CONNSetError(conn,
				conn->con->errorMessage(),
				conn->con->errorNumber(),
				conn->con->errorSqlState());
			debugPrintf("  Set Isolation Level: failed\n");
			success=SQL_SUCCESS_WITH_INFO;
		}
		conn->setisolationlevel=false;
	}

	// enable kerberos or tls
	if (sqlrconnection::isYes(conn->krb)) {
		conn->con->enableKerberos(conn->krbservice,
							conn->krbmech,
							conn->krbflags);
	} else if (sqlrconnection::isYes(conn->tls)) {
		conn->con->enableTls(conn->tlsversion,
						conn->tlscert,
						conn->tlspassword,
						conn->tlsciphers,
						conn->tlsvalidate,
						conn->tlsca,
						conn->tlsdepth);
	}

	conn->con->setBindVariableDelimiters(conn->bindvariabledelimiters);
	if (conn->quoteescapes[0]) {
		conn->con->setQuoteEscapes(conn->quoteescapes);
	}

	// if we're not doing lazy connects, then do something lightweight
	// that will verify whether SQL Relay is available or not
	if (!conn->lazyconnect) {
		if (!conn->con->identify()) {
			SQLR_CONNSetError(conn,
				conn->con->errorMessage(),
				conn->con->errorNumber(),
				conn->con->errorSqlState());
			delete conn->con;
			conn->con=NULL;
		}
		return SQL_ERROR;
	}

	// select the database
	// If fails, we don't want the entire connection to fail.  Just set
	// the error and return SUCCESS_WITH_INFO.
	if (!charstring::isNullOrEmpty(conn->db)) {
		if (conn->con->selectDatabase(conn->db)) {
			debugPrintf("  Select Database: success\n");
		} else {
			SQLR_CONNSetError(conn,
				conn->con->errorMessage(),
				conn->con->errorNumber(),
				conn->con->errorSqlState());
			debugPrintf("  Select Database: failed\n");
			success=SQL_SUCCESS_WITH_INFO;
		}
	}

	// don't allow the result set buffer size to be set to "fetch all rows"
	if (!conn->resultsetbuffersize) {
		conn->resultsetbuffersize=1;
	}

	return success;
}

SQLRETURN SQL_API SQLConnect(SQLHDBC connectionhandle,
					SQLCHAR *dsn,
					SQLSMALLINT dsnlength,
					SQLCHAR *user,
					SQLSMALLINT userlength,
					SQLCHAR *password,
					SQLSMALLINT passwordlength) {
	debugFunction();
	return SQLR_SQLConnect(connectionhandle,NULL,dsn,dsnlength,
				user,userlength,password,passwordlength);
}

SQLRETURN SQL_API SQLCopyDesc(SQLHDESC SourceDescHandle,
					SQLHDESC TargetDescHandle) {
	debugFunction();
	// descriptor field copy is not implemented
	// (rowdesc/paramdesc don't actually track field state)
	return SQL_ERROR;
}

#if (ODBCVER < 0x0300)
SQLRETURN SQL_API SQLDataSources(SQLHENV environmenthandle,
					SQLUSMALLINT Direction,
					SQLCHAR *ServerName,
					SQLSMALLINT BufferLength1,
					SQLSMALLINT *NameLength1,
					SQLCHAR *Description,
					SQLSMALLINT BufferLength2,
					SQLSMALLINT *NameLength2) {
	debugFunction();
	// FIXME: this is allegedly mapped in ODBC3 but I can't tell what to
	return SQL_ERROR;
}
#endif

SQLRETURN SQL_API SQLDescribeCol(SQLHSTMT statementhandle,
					SQLUSMALLINT columnnumber,
					SQLCHAR *columnname,
					SQLSMALLINT bufferlength,
					SQLSMALLINT *namelength,
					SQLSMALLINT *datatype,
					SQLULEN *columnsize,
					SQLSMALLINT *decimaldigits,
					SQLSMALLINT *nullable) {
	debugFunction();
	debugPrintf("  columnnumber : %d\n",(int)columnnumber);

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// make sure we're attempting to get a valid column
	uint32_t	colcount=stmt->cur->colCount();
	if (columnnumber<1 || columnnumber>colcount) {
		debugPrintf("  invalid column: %d\n",columnnumber);
		SQLR_STMTSetError(stmt,NULL,0,"07009");
		return SQL_ERROR;
	}

	// get a zero-based version of the columnnumber
	uint32_t	col=columnnumber-1;

	if (columnname) {
		charstring::safeCopy((char *)columnname,bufferlength,
					stmt->cur->getColumnName(col));
		debugPrintf("  columnname   : %s\n",columnname);
	}
	if (namelength) {
		*namelength=charstring::getLength((const char *)columnname);
		debugPrintf("  namelength   : %d\n",*namelength);
	}
	if (datatype) {
		*datatype=SQLR_MapColumnType(stmt->conn,stmt->cur,col);
		debugPrintf("  datatype     : %s\n",
					stmt->cur->getColumnType(col));
	}
	if (columnsize) {
		*columnsize=SQLR_GetColumnSize(stmt->conn,stmt->cur,col);
		debugPrintf("  columnsize   : %lld\n",(uint64_t)*columnsize);
	}
	if (decimaldigits) {
		*decimaldigits=(SQLSMALLINT)stmt->cur->getColumnScale(col);
		debugPrintf("  decimaldigits: %d\n",*decimaldigits);
	}
	if (nullable) {
		*nullable=(stmt->cur->getColumnIsNullable(col))?
						SQL_NULLABLE:SQL_NO_NULLS;
		debugPrintf("  nullable     : %d\n",
				stmt->cur->getColumnIsNullable(col));
	}

	return SQL_SUCCESS;
}

SQLRETURN SQL_API SQLDisconnect(SQLHDBC connectionhandle) {
	debugFunction();

	CONN	*conn=(CONN *)connectionhandle;
	if (connectionhandle==SQL_NULL_HANDLE || !conn || !conn->con) {
		if (!conn) {
			debugPrintf("  NULL conn handle\n");
		} else {
			debugPrintf("  NULL conn->con handle\n");
		}
		return SQL_INVALID_HANDLE;
	}

	conn->con->endSession();

	return SQL_SUCCESS;
}

static SQLRETURN SQLR_SQLEndTran(SQLSMALLINT handletype,
					SQLHANDLE handle,
					SQLSMALLINT completiontype) {
	debugFunction();

	switch (handletype) {
		case SQL_HANDLE_ENV:
		{
			debugPrintf("  handletype: SQL_HANDLE_ENV\n");

			ENV	*env=(ENV *)handle;
			if (handle==SQL_NULL_HENV || !env) {
				debugPrintf("  NULL env handle\n");
				return SQL_INVALID_HANDLE;
			}

			for (listnode<CONN *>	*node=
						env->connlist.getFirst();
						node; node=node->getNext()) {

				if (completiontype==SQL_COMMIT) {
					debugPrintf("  commit\n");
					node->getValue()->con->commit();
				} else if (completiontype==SQL_ROLLBACK) {
					debugPrintf("  rollback\n");
					node->getValue()->con->rollback();
				}
			}

			return SQL_SUCCESS;
		}
		case SQL_HANDLE_DBC:
		{
			debugPrintf("  handletype: SQL_HANDLE_DBC\n");

			CONN	*conn=(CONN *)handle;
			if (handle==SQL_NULL_HANDLE || !conn || !conn->con) {
				if (!conn) {
					debugPrintf("  NULL conn handle\n");
				} else {
					debugPrintf("  NULL conn->con "
								"handle\n");
				}
				return SQL_INVALID_HANDLE;
			}

			if (completiontype==SQL_COMMIT) {
				debugPrintf("  commit\n");
				conn->con->commit();
			} else if (completiontype==SQL_ROLLBACK) {
				debugPrintf("  rollback\n");
				conn->con->rollback();
			}

			return SQL_SUCCESS;
		}
		default:
			debugPrintf("  invalid handletype\n");
			return SQL_ERROR;
	}
}

SQLRETURN SQL_API SQLEndTran(SQLSMALLINT handletype,
					SQLHANDLE handle,
					SQLSMALLINT completiontype) {
	debugFunction();
	return SQLR_SQLEndTran(handletype,handle,completiontype);
}

static SQLRETURN SQLR_SQLGetDiagRec(SQLSMALLINT handletype,
					SQLHANDLE handle,
					SQLSMALLINT recnumber,
					SQLCHAR *sqlstate,
					SQLINTEGER *nativeerror,
					SQLCHAR *messagetext,
					SQLSMALLINT bufferlength,
					SQLSMALLINT *textlength);

SQLRETURN SQL_API SQLError(SQLHENV environmenthandle,
					SQLHDBC connectionhandle,
					SQLHSTMT statementhandle,
					SQLCHAR *sqlstate,
					SQLINTEGER *nativeerror,
					SQLCHAR *messagetext,
					SQLSMALLINT bufferlength,
					SQLSMALLINT *textlength) {
	debugFunction();

	SQLRETURN	retval=SQL_NO_DATA;
	SQLSMALLINT	*recnumber=NULL;

	if (environmenthandle && environmenthandle!=SQL_NULL_HENV) {

		debugPrintf("  handletype: SQL_HANDLE_ENV\n");

		recnumber=&(((ENV *)environmenthandle)->sqlerrorindex);
		if (*recnumber) {
			retval=SQLR_SQLGetDiagRec(SQL_HANDLE_ENV,
						(SQLHANDLE)environmenthandle,
						*recnumber,sqlstate,
						nativeerror,messagetext,
						bufferlength,textlength);
			(*recnumber)--;
		} else {
			debugPrintf("  no more records\n");
		}
		return retval;

	} else if (connectionhandle && connectionhandle!=SQL_NULL_HANDLE) {

		debugPrintf("  handletype: SQL_HANDLE_DBC\n");

		recnumber=&(((CONN *)connectionhandle)->sqlerrorindex);
		if (*recnumber) {
			retval=SQLR_SQLGetDiagRec(SQL_HANDLE_DBC,
						(SQLHANDLE)connectionhandle,
						*recnumber,sqlstate,
						nativeerror,messagetext,
						bufferlength,textlength);
			(*recnumber)--;
		} else {
			debugPrintf("  no more records\n");
		}
		return retval;

	} else if (statementhandle && statementhandle!=SQL_NULL_HSTMT) {

		debugPrintf("  handletype: SQL_HANDLE_STMT\n");

		STMT	*stmt=(STMT *)statementhandle;
		recnumber=&(stmt->sqlerrorindex);
		if (*recnumber) {
			retval=SQLR_SQLGetDiagRec(SQL_HANDLE_STMT,
						(SQLHANDLE)statementhandle,
						*recnumber,sqlstate,
						nativeerror,messagetext,
						bufferlength,textlength);

			// move on to the next record, if there is one
			*recnumber=(*recnumber<stmt->diagrecordcount)?
							*recnumber+1:0;
		} else {
			debugPrintf("  no more records\n");
		}
		return retval;
	}
	debugPrintf("  no valid handle\n");
	return SQL_INVALID_HANDLE;
}

static SQLRETURN SQLR_ParseNumeric(STMT *stmt,
					SQL_NUMERIC_STRUCT *ns,
					const char *value,
					uint32_t valuesize) {
	debugFunction();

	// The value is an unsigned, little-endian, scaled integer of
	// SQL_MAX_NUMERIC_LEN bytes, so 10.001 with a scale of 4 is 100010,
	// or "AA 86 01 00 ... 00".  It can be wider than 64 bits, so each
	// digit is added to the whole array, in base 256.
	bytestring::zero(ns->val,SQL_MAX_NUMERIC_LEN);
	ns->precision=0;
	ns->scale=0;

	// sign 1 is positive, 0 is negative
	ns->sign=1;

	// NULL is not parsed
	if (!value) {
		return SQL_SUCCESS;
	}

	// skip blanks around the value
	uint32_t	end=0;
	while (end<valuesize && value[end]) {
		end++;
	}
	while (end && character::isWhitespace(value[end-1])) {
		end--;
	}
	uint32_t	i=0;
	while (i<end && character::isWhitespace(value[i])) {
		i++;
	}

	// sign
	if (i<end && (value[i]=='-' || value[i]=='+')) {
		ns->sign=(value[i]=='+');
		i++;
	}

	// digits, with an optional decimal point
	uint32_t	first=i;
	int64_t		digits=0;
	int64_t		wholedigits=-1;
	int64_t		firstnonzero=-1;
	int64_t		lastnonzero=-1;
	for (; i<end; i++) {
		if (character::isDigit(value[i])) {
			if (value[i]!='0') {
				if (firstnonzero==-1) {
					firstnonzero=digits;
				}
				lastnonzero=digits;
			}
			digits++;
		} else if (value[i]=='.' && wholedigits==-1) {
			wholedigits=digits;
		} else {
			break;
		}
	}
	bool	decimal=(wholedigits!=-1);
	if (!decimal) {
		wholedigits=digits;
	}

	// exponent
	bool	valid=(digits>0);
	int64_t	exponent=0;
	if (valid && i<end && (value[i]=='E' || value[i]=='e')) {
		i++;
		bool	negative=false;
		if (i<end && (value[i]=='-' || value[i]=='+')) {
			negative=(value[i]=='-');
			i++;
		}
		valid=(i<end);
		for (; i<end && character::isDigit(value[i]); i++) {
			// a larger exponent gives the same result
			if (exponent<=999999999) {
				exponent=exponent*10+(value[i]-'0');
			}
		}
		if (negative) {
			exponent=-exponent;
		}
	}
	if (!valid || i!=end) {
		SQLR_STMTSetError(stmt,
			"Invalid character value for cast specification",
			0,"22018");
		return SQL_ERROR;
	}

	// whole digits, leading zeros dropped, at most 38 of them
	int64_t	point=wholedigits+exponent;
	int64_t	whole=(firstnonzero!=-1 && firstnonzero<point)?
						point-firstnonzero:0;
	if (whole>38) {
		SQLR_STMTSetError(stmt,"Numeric value out of range",0,"22003");
		return SQL_ERROR;
	}

	// fraction digits, cut from the right to 38 digits in all,
	// where a zero whole part counts as one digit
	int64_t	precision=(whole)?whole:1;
	int64_t	fraction=(digits>point)?digits-point:0;
	bool	cut=false;
	if (precision+fraction>38) {
		fraction=38-precision;
		cut=(lastnonzero!=-1 && lastnonzero>=point+fraction);
	}
	ns->precision=(SQLCHAR)(precision+fraction);
	ns->scale=(SQLSCHAR)fraction;

	// val=val*10+digit, with zeros where the exponent moved the point
	// past the digits
	for (int64_t d=point-whole; d<point+fraction; d++) {
		uint16_t	carry=0;
		if (d>=0 && d<digits) {
			// skip the decimal point
			int64_t	pos=first+d+((decimal && d>=wholedigits)?1:0);
			carry=value[pos]-'0';
		}
		for (uint8_t j=0; j<SQL_MAX_NUMERIC_LEN; j++) {
			uint16_t	current=ns->val[j]*10+carry;
			ns->val[j]=current&0xff;
			carry=current>>8;
		}
	}

	if (cut) {
		SQLR_STMTSetError(stmt,"Fractional truncation",0,"01S07");
		return SQL_SUCCESS_WITH_INFO;
	}
	return SQL_SUCCESS;
}

static void SQLR_ParseInterval(SQL_INTERVAL_STRUCT *is,
				const char *value, uint32_t valuesize) {
	debugFunction();

	// FIXME: implement
	is->interval_type=(SQLINTERVAL)0;
	is->interval_sign=0;
	is->intval.day_second.day=0;
	is->intval.day_second.hour=0;
	is->intval.day_second.minute=0;
	is->intval.day_second.second=0;
	is->intval.day_second.fraction=0;

	//typedef struct tagSQL_INTERVAL_STRUCT
	//   {
	//   SQLINTERVAL interval_type;
	//   SQLSMALLINT   interval_sign;
	//   union
	//      {
	//      SQL_YEAR_MONTH_STRUCT year_month;
	//      SQL_DAY_SECOND_STRUCT day_second;
	//      } intval;
	//   }SQLINTERVAL_STRUCT;
	//
	//typedef enum
	//   {
	//   SQL_IS_YEAR=1,
	//   SQL_IS_MONTH=2,
	//   SQL_IS_DAY=3,
	//   SQL_IS_HOUR=4,
	//   SQL_IS_MINUTE=5,
	//   SQL_IS_SECOND=6,
	//   SQL_IS_YEAR_TO_MONTH=7,
	//   SQL_IS_DAY_TO_HOUR=8,
	//   SQL_IS_DAY_TO_MINUTE=9,
	//   SQL_IS_DAY_TO_SECOND=10,
	//   SQL_IS_HOUR_TO_MINUTE=11,
	//   SQL_IS_HOUR_TO_SECOND=12,
	//   SQL_IS_MINUTE_TO_SECOND=13,
	//   }SQLINTERVAL;
	//
	//typedef struct tagSQL_YEAR_MONTH
	//   {
	//   SQLUINTEGER year;
	//   SQLUINTEGER month;
	//   }SQL_YEAR_MOHTH_STRUCT;
	//
	//typedef struct tagSQL_DAY_SECOND
	//   {
	//   SQLUINTEGER day;
	//   SQLUNINTEGER hour;
	//   SQLUINTEGER minute;
	//   SQLUINTEGER second;
	//   SQLUINTEGER fraction;
	//   }SQL_DAY_SECOND_STRUCT;
}

static char SQLR_CharToHex(const char input) {
	debugFunction();
	char	ch=input;
	character::upper(ch);
	if (ch>='0' && ch<='9') {
		ch=ch-'0';
	} else if (ch>='A' && ch<='F') {
		ch=ch-'A'+10;
	} else {
		ch=0;
	}
	return ch;
}

static void SQLR_ParseGuid(SQLGUID *guid,
				const char *value, uint32_t valuesize) {
	debugFunction();

	// GUID:
	// 8 digits - 4 digits - 4 digits - 4 digits - 12 digits
	// (all digits hex)
	// XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX

	// sanity check
	if (valuesize!=36 ||
		value[8]!='-' || value[13]!='-' ||
		value[18]!='-' || value[23]!='-') {
		bytestring::zero(guid,sizeof(SQLGUID));
		return;
	}

	// 8 hex digits (uint32_t)
	for (uint16_t i=0; i<8; i++) {
		guid->Data1=guid->Data1*16+SQLR_CharToHex(value[i]);
	}

	// dash

	// 4 hex digits (uint16_t)
	for (uint16_t i=9; i<13; i++) {
		guid->Data2=guid->Data2*16+SQLR_CharToHex(value[i]);
	}

	// dash

	// 4 hex digits (uint16_t)
	for (uint16_t i=14; i<18; i++) {
		guid->Data3=guid->Data3*16+SQLR_CharToHex(value[i]);
	}

	// dash

	// 4 hex digits (byte_t)
	guid->Data4[0]=SQLR_CharToHex(value[19])*16+SQLR_CharToHex(value[20]);
	guid->Data4[1]=SQLR_CharToHex(value[21])*16+SQLR_CharToHex(value[22]);

	// dash

	// 12 hex digits (byte_t)
	guid->Data4[2]=SQLR_CharToHex(value[24])*16+SQLR_CharToHex(value[25]);
	guid->Data4[3]=SQLR_CharToHex(value[26])*16+SQLR_CharToHex(value[27]);
	guid->Data4[4]=SQLR_CharToHex(value[28])*16+SQLR_CharToHex(value[29]);
	guid->Data4[5]=SQLR_CharToHex(value[30])*16+SQLR_CharToHex(value[31]);
	guid->Data4[6]=SQLR_CharToHex(value[32])*16+SQLR_CharToHex(value[33]);
	guid->Data4[7]=SQLR_CharToHex(value[34])*16+SQLR_CharToHex(value[35]);
}

static SQLLEN SQLR_FixedTypeSize(SQLSMALLINT valuetype) {
	switch (valuetype) {
		case SQL_C_SLONG:
		case SQL_C_LONG:
		case SQL_C_ULONG:
			return sizeof(int32_t);
		case SQL_C_SSHORT:
		case SQL_C_SHORT:
		case SQL_C_USHORT:
			return sizeof(int16_t);
		case SQL_C_FLOAT:
			return sizeof(float);
		case SQL_C_DOUBLE:
			return sizeof(double);
		case SQL_C_NUMERIC:
			return sizeof(SQL_NUMERIC_STRUCT);
		case SQL_C_DATE:
		case SQL_C_TYPE_DATE:
			return sizeof(DATE_STRUCT);
		case SQL_C_TIME:
		case SQL_C_TYPE_TIME:
			return sizeof(TIME_STRUCT);
		case SQL_C_TIMESTAMP:
		case SQL_C_TYPE_TIMESTAMP:
			return sizeof(TIMESTAMP_STRUCT);
		case SQL_C_INTERVAL_YEAR:
		case SQL_C_INTERVAL_MONTH:
		case SQL_C_INTERVAL_DAY:
		case SQL_C_INTERVAL_HOUR:
		case SQL_C_INTERVAL_MINUTE:
		case SQL_C_INTERVAL_SECOND:
		case SQL_C_INTERVAL_YEAR_TO_MONTH:
		case SQL_C_INTERVAL_DAY_TO_HOUR:
		case SQL_C_INTERVAL_DAY_TO_MINUTE:
		case SQL_C_INTERVAL_DAY_TO_SECOND:
		case SQL_C_INTERVAL_HOUR_TO_MINUTE:
		case SQL_C_INTERVAL_HOUR_TO_SECOND:
		case SQL_C_INTERVAL_MINUTE_TO_SECOND:
			return sizeof(SQL_INTERVAL_STRUCT);
		case SQL_C_BIT:
		case SQL_C_TINYINT:
		case SQL_C_STINYINT:
		case SQL_C_UTINYINT:
			return sizeof(char);
		case SQL_C_SBIGINT:
		case SQL_C_UBIGINT:
			return sizeof(int64_t);
		case SQL_C_GUID:
			return sizeof(SQLGUID);
		default:
			return 0;
	}
}

// returns the size of one element of a parameter's value array, which is how
// far to step that array to get from one parameter set to the next
static SQLLEN SQLR_ParamElementSize(SQLSMALLINT valuetype,
					SQLLEN bufferlength) {

	switch (valuetype) {

		// for character and binary data, the buffer length is the
		// element size, even when the data itself is shorter
		case SQL_C_CHAR:
		case SQL_C_BINARY:
			return bufferlength;
		default:
			break;
	}

	// for everything else, an explicit buffer length still wins, but
	// apps usually leave it 0 and rely on the fixed size of the type
	if (bufferlength>0) {
		return bufferlength;
	}

	switch (valuetype) {
		case SQL_C_LONG:
		case SQL_C_SLONG:
		case SQL_C_ULONG:
			return sizeof(SQLINTEGER);
		case SQL_C_SHORT:
		case SQL_C_SSHORT:
		case SQL_C_USHORT:
			return sizeof(SQLSMALLINT);
		case SQL_C_TINYINT:
		case SQL_C_STINYINT:
		case SQL_C_UTINYINT:
		case SQL_C_BIT:
			return sizeof(SQLCHAR);
		case SQL_C_SBIGINT:
		case SQL_C_UBIGINT:
			return 8;
		case SQL_C_FLOAT:
			return sizeof(SQLREAL);
		case SQL_C_DOUBLE:
			return sizeof(SQLDOUBLE);
		case SQL_C_NUMERIC:
			return sizeof(SQL_NUMERIC_STRUCT);
		case SQL_C_DATE:
		case SQL_C_TYPE_DATE:
			return sizeof(DATE_STRUCT);
		case SQL_C_TIME:
		case SQL_C_TYPE_TIME:
			return sizeof(TIME_STRUCT);
		case SQL_C_TIMESTAMP:
		case SQL_C_TYPE_TIMESTAMP:
			return sizeof(TIMESTAMP_STRUCT);
		case SQL_C_INTERVAL_YEAR:
		case SQL_C_INTERVAL_MONTH:
		case SQL_C_INTERVAL_DAY:
		case SQL_C_INTERVAL_HOUR:
		case SQL_C_INTERVAL_MINUTE:
		case SQL_C_INTERVAL_SECOND:
		case SQL_C_INTERVAL_YEAR_TO_MONTH:
		case SQL_C_INTERVAL_DAY_TO_HOUR:
		case SQL_C_INTERVAL_DAY_TO_MINUTE:
		case SQL_C_INTERVAL_DAY_TO_SECOND:
		case SQL_C_INTERVAL_HOUR_TO_MINUTE:
		case SQL_C_INTERVAL_HOUR_TO_SECOND:
		case SQL_C_INTERVAL_MINUTE_TO_SECOND:
			return sizeof(SQL_INTERVAL_STRUCT);
		case SQL_C_GUID:
			return sizeof(SQLGUID);
		default:
			return bufferlength;
	}
}

// steps "pv" and "ind" from a parameter's value and indicator arrays to the
// elements for "paramset"
static void SQLR_StepParam(STMT *stmt,
				SQLULEN paramset,
				SQLSMALLINT valuetype,
				SQLLEN bufferlength,
				SQLPOINTER *pv,
				SQLLEN **ind) {

	if (stmt->paramsetsize<=1) {
		return;
	}

	SQLULEN	bindoffset=
		(stmt->parambindoffsetptr)?*(stmt->parambindoffsetptr):0;

	if (stmt->parambindtype) {

		// row-wise: the attribute is the stride
		SQLULEN	rowoffset=bindoffset+stmt->parambindtype*paramset;
		if (*pv) {
			*pv=(SQLPOINTER)((unsigned char *)*pv+rowoffset);
		}
		if (*ind) {
			*ind=(SQLLEN *)((unsigned char *)*ind+rowoffset);
		}

	} else {

		// column-wise: the value array steps by the parameter's own
		// element size, the indicator array by sizeof(SQLLEN)
		SQLLEN	elementsize=
			SQLR_ParamElementSize(valuetype,bufferlength);
		if (*pv && elementsize>0) {
			*pv=(SQLPOINTER)((unsigned char *)*pv+
					bindoffset+elementsize*paramset);
		} else if (*pv) {
			*pv=(SQLPOINTER)((unsigned char *)*pv+bindoffset);
		}
		if (*ind) {
			*ind=(SQLLEN *)((unsigned char *)*ind+
					bindoffset+sizeof(SQLLEN)*paramset);
		}
	}
}

// moves the statement's diagnostic record into a new record, for
// "rownumber" and "columnnumber" of a rowset or of a parameter array,
// or returns NULL if it is clear
static diagrecord *SQLR_STMTTakeDiagRecord(STMT *stmt,
						SQLLEN rownumber,
						SQLINTEGER columnnumber);

// replaces the statement's diagnostic records with "recs",
// taking their messages
static void SQLR_STMTSetDiagRecords(STMT *stmt,
					singlylinkedlist<diagrecord *> *recs);

// moves the statement's diagnostic record for "parameternumber" of
// "paramset" into "recs", a warning at the end, an error ahead of the
// set's warnings, which follow "setprev"
static void SQLR_KeepParamDiagRecord(STMT *stmt,
					singlylinkedlist<diagrecord *> *recs,
					listnode<diagrecord *> *setprev,
					SQLULEN paramset,
					SQLUSMALLINT parameternumber,
					SQLRETURN result) {

	// record numbers are SQLSMALLINTs so keep 32767 at most
	if (recs->getCount()>=32767) {
		return;
	}

	diagrecord	*rec=SQLR_STMTTakeDiagRecord(stmt,paramset+1,
							parameternumber);
	if (!rec) {
		return;
	}
	if (result==SQL_SUCCESS_WITH_INFO) {
		recs->append(rec);
	} else if (setprev) {
		recs->insertAfter(setprev,rec);
	} else {
		recs->prepend(rec);
	}
}

static SQLRETURN SQLR_FetchOutputBinds(SQLHSTMT statementhandle,
					SQLULEN paramset,
					singlylinkedlist<diagrecord *> *recs,
					listnode<diagrecord *> *setprev) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;

	SQLRETURN	retval=SQL_SUCCESS;

	for (listnode<int32_t> *node=
				stmt->outputbinds.getKeys()->getFirst();
				node; node=node->getNext()) {

		// step to this parameter set's value and indicator
		outputbind	sob=
			*(stmt->outputbinds.getValue(node->getValue()));
		SQLR_StepParam(stmt,paramset,sob.valuetype,sob.bufferlength,
					&sob.parametervalue,&sob.strlen_or_ind);
		outputbind	*ob=&sob;

		// convert parameternumber to a string
		char	*parametername=charstring::parseNumber(
						ob->parameternumber);
		debugPrintf("\n");
		debugPrintf("  parametername: %s\n",parametername);
		debugPrintf("  parameternumber: %d\n",ob->parameternumber);
		debugPrintf("  valuetype: %d\n",ob->valuetype);
		debugPrintf("  lengthprecision: %lld\n",
					(uint64_t)ob->lengthprecision);
		debugPrintf("  parameterscale: %ld\n",ob->parameterscale);
		debugPrintf("  bufferlength: %lld\n",
					(uint64_t)ob->bufferlength);
		debugPrintf("  strlen_or_ind: %lld\n",
					(uint64_t)ob->strlen_or_ind);

		// FIXME: handle NULL values

		if (!ob->parametervalue) {
			debugPrintf("  parametervalue is NULL, "
					"(not copying out any value)\n");
			delete[] parametername;
			continue;
		}

		switch (ob->valuetype) {
			case SQL_C_CHAR:
				{
				debugPrintf("  valuetype: SQL_C_CHAR\n");
				// for LONGVARCHAR the server-side bind is
				// a CLOB, so use the CLOB accessor
				const char	*str=
					(ob->parametertype==SQL_LONGVARCHAR ||
					 ob->parametertype==SQL_WLONGVARCHAR)?
					stmt->cur->getOutputBindClob(
								parametername):
					stmt->cur->getOutputBindString(
								parametername);
				uint32_t	len=
					stmt->cur->getOutputBindLength(
								parametername);
				if (!str) {
					debugPrintf("  value is NULL\n");
					if (ob->strlen_or_ind) {
						*(ob->strlen_or_ind)=
							SQL_NULL_DATA;
					} else {
						debugPrintf("  strlen_or_ind "
								"is NULL\n");
					}
				} else {

					// make sure to incldue the
					// null-terminator
					charstring::safeCopy(
						(char *)ob->parametervalue,
						ob->bufferlength,
						str,len+1);

					// make sure to null-terminate
					// (even if data has to be truncated)
					((char *)ob->parametervalue)[
						ob->bufferlength-1]='\0';

					if (ob->strlen_or_ind) {
						*(ob->strlen_or_ind)=len;
					} else {
						debugPrintf("  strlen_or_ind "
								"is NULL\n");
					}
					debugPrintf("  value: \"%.*s\" (%d)\n",
								(int)len,str,len);
				}
				}
				break;
			case SQL_C_SLONG:
			case SQL_C_LONG:
				debugPrintf("  valuetype: "
					"SQL_C_SLONG/SQL_C_LONG\n");
				*((int32_t *)ob->parametervalue)=
					(int32_t)
					stmt->cur->getOutputBindInteger(
								parametername);
				debugPrintf("  value: %d\n",
					*((int32_t *)ob->parametervalue));
				break;
			//case SQL_C_BOOKMARK:
			//	(dup of SQL_C_ULONG)
			case SQL_C_ULONG:
				debugPrintf("  valuetype: "
					"SQL_C_ULONG/SQL_C_BOOKMARK\n");
				*((uint32_t *)ob->parametervalue)=
					(uint32_t)
					stmt->cur->getOutputBindInteger(
								parametername);
				debugPrintf("  value: %d\n",
					*((int32_t *)ob->parametervalue));
				break;
			case SQL_C_SSHORT:
			case SQL_C_SHORT:
				debugPrintf("  valuetype: "
					"SQL_C_SSHORT/SQL_C_SHORT\n");
				*((int16_t *)ob->parametervalue)=
					(int16_t)
					stmt->cur->getOutputBindInteger(
								parametername);
				debugPrintf("  value: %d\n",
					*((int16_t *)ob->parametervalue));
				break;
			case SQL_C_USHORT:
				debugPrintf("  valuetype: SQL_C_USHORT\n");
				*((uint16_t *)ob->parametervalue)=
					(uint16_t)
					stmt->cur->getOutputBindInteger(
								parametername);
				debugPrintf("  value: %d\n",
					*((int16_t *)ob->parametervalue));
				break;
			case SQL_C_FLOAT:
				debugPrintf("  valuetype: SQL_C_FLOAT\n");
				*((float *)ob->parametervalue)=
					(float)stmt->cur->getOutputBindDouble(
								parametername);
				break;
			case SQL_C_DOUBLE:
				debugPrintf("  valuetype: SQL_C_DOUBLE\n");
				*((double *)ob->parametervalue)=
					(double)stmt->cur->getOutputBindDouble(
								parametername);
				break;
			case SQL_C_NUMERIC:
				{
				debugPrintf("  valuetype: SQL_C_NUMERIC\n");
				SQLRETURN	numericresult;
				numericresult=SQLR_ParseNumeric(stmt,
					(SQL_NUMERIC_STRUCT *)
							ob->parametervalue,
					stmt->cur->getOutputBindString(
							parametername),
					stmt->cur->getOutputBindLength(
							parametername));
				if (numericresult!=SQL_SUCCESS) {
					SQLR_KeepParamDiagRecord(stmt,recs,
							setprev,paramset,
							ob->parameternumber,
							numericresult);
				}
				if (numericresult==SQL_ERROR) {
					delete[] parametername;
					return SQL_ERROR;
				}
				if (numericresult==SQL_SUCCESS_WITH_INFO) {
					retval=SQL_SUCCESS_WITH_INFO;
				}
				}
				break;
			case SQL_C_DATE:
			case SQL_C_TYPE_DATE:
				{
				debugPrintf("  valuetype: "
					"SQL_C_DATE/SQL_C_TYPE_DATE\n");
				int16_t	year;
				int16_t	month;
				int16_t	day;
				int16_t	hour;
				int16_t	minute;
				int16_t	second;
				int32_t	microsecond;
				const char	*tz;
				bool	isnegative;
				stmt->cur->getOutputBindDate(
							parametername,
							&year,&month,&day,
							&hour,&minute,&second,
							&microsecond,&tz,
							&isnegative);
				DATE_STRUCT	*ds=
					(DATE_STRUCT *)ob->parametervalue;
				ds->year=year;
				ds->month=month;
				ds->day=day;

				debugPrintf("    year: %d\n",ds->year);
				debugPrintf("    month: %d\n",ds->month);
				debugPrintf("    day: %d\n",ds->day);
				}
				break;
			case SQL_C_TIME:
			case SQL_C_TYPE_TIME:
				{
				debugPrintf("  valuetype: "
					"SQL_C_TIME/SQL_C_TYPE_TIME\n");
				int16_t	year;
				int16_t	month;
				int16_t	day;
				int16_t	hour;
				int16_t	minute;
				int16_t	second;
				int32_t	microsecond;
				const char	*tz;
				bool	isnegative;
				stmt->cur->getOutputBindDate(
							parametername,
							&year,&month,&day,
							&hour,&minute,&second,
							&microsecond,&tz,
							&isnegative);
				TIME_STRUCT	*ts=
					(TIME_STRUCT *)ob->parametervalue;
				ts->hour=hour;
				ts->minute=minute;
				ts->second=second;

				debugPrintf("    hour: %d\n",ts->hour);
				debugPrintf("    minute: %d\n",ts->minute);
				debugPrintf("    second: %d\n",ts->second);
				}
				break;
			case SQL_C_TIMESTAMP:
			case SQL_C_TYPE_TIMESTAMP:
				{
				debugPrintf("  valuetype: "
					"SQL_C_TIMESTAMP/"
					"SQL_C_TYPE_TIMESTAMP\n");
				int16_t	year;
				int16_t	month;
				int16_t	day;
				int16_t	hour;
				int16_t	minute;
				int16_t	second;
				int32_t	microsecond;
				const char	*tz;
				bool	isnegative;
				stmt->cur->getOutputBindDate(parametername,
							&year,&month,&day,
							&hour,&minute,&second,
							&microsecond,&tz,
							&isnegative);
				TIMESTAMP_STRUCT	*ts=
					(TIMESTAMP_STRUCT *)ob->parametervalue;
				ts->year=year;
				ts->month=month;
				ts->day=day;
				ts->hour=hour;
				ts->minute=minute;
				ts->second=second;
				ts->fraction=microsecond*1000;

				debugPrintf("    year: %d\n",ts->year);
				debugPrintf("    month: %d\n",ts->month);
				debugPrintf("    day: %d\n",ts->day);
				debugPrintf("    hour: %d\n",ts->hour);
				debugPrintf("    minute: %d\n",ts->minute);
				debugPrintf("    second: %d\n",ts->second);
				debugPrintf("    fraction: %d\n",ts->fraction);
				}
				break;
			case SQL_C_INTERVAL_YEAR:
			case SQL_C_INTERVAL_MONTH:
			case SQL_C_INTERVAL_DAY:
			case SQL_C_INTERVAL_HOUR:
			case SQL_C_INTERVAL_MINUTE:
			case SQL_C_INTERVAL_SECOND:
			case SQL_C_INTERVAL_YEAR_TO_MONTH:
			case SQL_C_INTERVAL_DAY_TO_HOUR:
			case SQL_C_INTERVAL_DAY_TO_MINUTE:
			case SQL_C_INTERVAL_DAY_TO_SECOND:
			case SQL_C_INTERVAL_HOUR_TO_MINUTE:
			case SQL_C_INTERVAL_HOUR_TO_SECOND:
			case SQL_C_INTERVAL_MINUTE_TO_SECOND:
				debugPrintf("  valuetype: "
					"SQL_C_INTERVAL_XXX\n");
				SQLR_ParseInterval(
					(SQL_INTERVAL_STRUCT *)
							ob->parametervalue,
					stmt->cur->getOutputBindString(
							parametername),
					stmt->cur->getOutputBindLength(
							parametername));
				break;
			//case SQL_C_VARBOOKMARK:
			//	(dup of SQL_C_BINARY)
			case SQL_C_BINARY:
				{
				debugPrintf("  valuetype: "
					"SQL_C_BINARY/SQL_C_VARBOOKMARK\n");
				const char	*blob=
					stmt->cur->getOutputBindBlob(
							parametername);
				uint32_t	bloblen=
					stmt->cur->getOutputBindLength(
							parametername);
				if (!blob) {
					if (ob->strlen_or_ind) {
						*(ob->strlen_or_ind)=
								SQL_NULL_DATA;
					}
				} else {
					bytestring::copy(
						ob->parametervalue,blob,
						(bloblen<(uint32_t)
							ob->bufferlength)?
							bloblen:
							(uint32_t)
							ob->bufferlength);
					if (ob->strlen_or_ind) {
						*(ob->strlen_or_ind)=bloblen;
					}
				}
				break;
				}
			case SQL_C_BIT:
				{
				debugPrintf("  valuetype: SQL_C_BIT\n");
				const char	*val=
					stmt->cur->getOutputBindString(
								parametername);
				((byte_t *)ob->parametervalue)[0]=
					(charstring::contains("YyTt",val) ||
					charstring::convertToInteger(val))?'1':'0';
				}
				break;
			case SQL_C_SBIGINT:
				debugPrintf("  valuetype: SQL_C_SBIGINT\n");
				*((int64_t *)ob->parametervalue)=
				(int64_t)stmt->cur->getOutputBindInteger(
								parametername);
				debugPrintf("  value: %lld\n",
					*((int64_t *)ob->parametervalue));
				break;
			case SQL_C_UBIGINT:
				debugPrintf("  valuetype: SQL_C_UBIGINT\n");
				*((uint64_t *)ob->parametervalue)=
				(uint64_t)stmt->cur->getOutputBindInteger(
								parametername);
				debugPrintf("  value: %lld\n",
					*((int64_t *)ob->parametervalue));
				break;
			case SQL_C_TINYINT:
			case SQL_C_STINYINT:
				debugPrintf("  valuetype: "
					"SQL_C_TINYINT/SQL_C_STINYINT\n");
				*((char *)ob->parametervalue)=
				(char)stmt->cur->getOutputBindInteger(
								parametername);
				break;
			case SQL_C_UTINYINT:
				debugPrintf("  valuetype: SQL_C_UTINYINT\n");
				*((byte_t *)ob->parametervalue)=
				(byte_t)stmt->cur->getOutputBindInteger(
								parametername);
				break;
			case SQL_C_GUID:
				debugPrintf("  valuetype: SQL_C_GUID\n");
				SQLR_ParseGuid(
					(SQLGUID *)ob->parametervalue,
					stmt->cur->getOutputBindString(
							parametername),
					stmt->cur->getOutputBindLength(
							parametername));
				break;
			default:
				debugPrintf("  invalue valuetype\n");
				break;
		}

		// for fixed-size types, set the indicator to the type size
		SQLLEN	fixedsize=SQLR_FixedTypeSize(ob->valuetype);
		if (fixedsize && ob->strlen_or_ind) {
			*(ob->strlen_or_ind)=fixedsize;
		}

		// clean up
		delete[] parametername;
	}
	return retval;
}

static SQLRETURN SQLR_FetchInputOutputBinds(
				SQLHSTMT statementhandle,
				SQLULEN paramset,
				singlylinkedlist<diagrecord *> *recs,
				listnode<diagrecord *> *setprev) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;

	SQLRETURN	retval=SQL_SUCCESS;

	for (listnode<int32_t> *node=
				stmt->inputoutputbinds.getKeys()->getFirst();
				node; node=node->getNext()) {

		// step to this parameter set's value and indicator
		outputbind	sob=
			*(stmt->inputoutputbinds.getValue(node->getValue()));
		SQLR_StepParam(stmt,paramset,sob.valuetype,sob.bufferlength,
					&sob.parametervalue,&sob.strlen_or_ind);
		outputbind	*ob=&sob;

		// convert parameternumber to a string
		char	*parametername=charstring::parseNumber(
						ob->parameternumber);
		debugPrintf("\n");
		debugPrintf("  parametername: %s\n",parametername);
		debugPrintf("  parameternumber: %d\n",ob->parameternumber);
		debugPrintf("  valuetype: %d\n",ob->valuetype);
		debugPrintf("  lengthprecision: %lld\n",
					(uint64_t)ob->lengthprecision);
		debugPrintf("  parameterscale: %ld\n",ob->parameterscale);
		debugPrintf("  bufferlength: %lld\n",
					(uint64_t)ob->bufferlength);
		debugPrintf("  strlen_or_ind: %lld\n",
					(uint64_t)ob->strlen_or_ind);

		// FIXME: handle NULL values

		if (!ob->parametervalue) {
			debugPrintf("  parametervalue is NULL, "
					"(not copying out any value)\n");
			delete[] parametername;
			continue;
		}

		switch (ob->valuetype) {
			case SQL_C_CHAR:
				{
				debugPrintf("  valuetype: SQL_C_CHAR\n");
				const char	*str=
					stmt->cur->getInputOutputBindString(
								parametername);
				uint32_t	len=
					stmt->cur->getInputOutputBindLength(
								parametername);
				if (!str) {
					debugPrintf("  value is NULL\n");
					if (ob->strlen_or_ind) {
						*(ob->strlen_or_ind)=
							SQL_NULL_DATA;
					} else {
						debugPrintf("  strlen_or_ind "
								"is NULL\n");
					}
				} else {

					// make sure to incldue the
					// null-terminator
					charstring::safeCopy(
						(char *)ob->parametervalue,
						ob->bufferlength,
						str,len+1);

					// make sure to null-terminate
					// (even if data has to be truncated)
					((char *)ob->parametervalue)[
						ob->bufferlength-1]='\0';

					if (ob->strlen_or_ind) {
						*(ob->strlen_or_ind)=len;
					} else {
						debugPrintf("  strlen_or_ind "
								"is NULL\n");
					}
					debugPrintf("  value: \"%.*s\" (%d)\n",
								(int)len,str,len);
				}
				}
				break;
			case SQL_C_SLONG:
			case SQL_C_LONG:
				debugPrintf("  valuetype: "
					"SQL_C_SLONG/SQL_C_LONG\n");
				*((int32_t *)ob->parametervalue)=
					(int32_t)
					stmt->cur->getInputOutputBindInteger(
								parametername);
				debugPrintf("  value: %d\n",
					*((int32_t *)ob->parametervalue));
				break;
			//case SQL_C_BOOKMARK:
			//	(dup of SQL_C_ULONG)
			case SQL_C_ULONG:
				debugPrintf("  valuetype: "
					"SQL_C_ULONG/SQL_C_BOOKMARK\n");
				*((uint32_t *)ob->parametervalue)=
					(uint32_t)
					stmt->cur->getInputOutputBindInteger(
								parametername);
				debugPrintf("  value: %d\n",
					*((int32_t *)ob->parametervalue));
				break;
			case SQL_C_SSHORT:
			case SQL_C_SHORT:
				debugPrintf("  valuetype: "
					"SQL_C_SSHORT/SQL_C_SHORT\n");
				*((int16_t *)ob->parametervalue)=
					(int16_t)
					stmt->cur->getInputOutputBindInteger(
								parametername);
				debugPrintf("  value: %d\n",
					*((int16_t *)ob->parametervalue));
				break;
			case SQL_C_USHORT:
				debugPrintf("  valuetype: SQL_C_USHORT\n");
				*((uint16_t *)ob->parametervalue)=
					(uint16_t)
					stmt->cur->getInputOutputBindInteger(
								parametername);
				debugPrintf("  value: %d\n",
					*((int16_t *)ob->parametervalue));
				break;
			case SQL_C_FLOAT:
				debugPrintf("  valuetype: SQL_C_FLOAT\n");
				*((float *)ob->parametervalue)=
					(float)stmt->cur->
						getInputOutputBindDouble(
								parametername);
				break;
			case SQL_C_DOUBLE:
				debugPrintf("  valuetype: SQL_C_DOUBLE\n");
				*((double *)ob->parametervalue)=
					(double)stmt->cur->
						getInputOutputBindDouble(
								parametername);
				break;
			case SQL_C_NUMERIC:
				{
				debugPrintf("  valuetype: SQL_C_NUMERIC\n");
				SQLRETURN	numericresult;
				numericresult=SQLR_ParseNumeric(stmt,
					(SQL_NUMERIC_STRUCT *)
							ob->parametervalue,
					stmt->cur->getInputOutputBindString(
								parametername),
					stmt->cur->getInputOutputBindLength(
								parametername));
				if (numericresult!=SQL_SUCCESS) {
					SQLR_KeepParamDiagRecord(stmt,recs,
							setprev,paramset,
							ob->parameternumber,
							numericresult);
				}
				if (numericresult==SQL_ERROR) {
					delete[] parametername;
					return SQL_ERROR;
				}
				if (numericresult==SQL_SUCCESS_WITH_INFO) {
					retval=SQL_SUCCESS_WITH_INFO;
				}
				}
				break;
			case SQL_C_DATE:
			case SQL_C_TYPE_DATE:
				{
				debugPrintf("  valuetype: "
					"SQL_C_DATE/SQL_C_TYPE_DATE\n");
				int16_t	year;
				int16_t	month;
				int16_t	day;
				int16_t	hour;
				int16_t	minute;
				int16_t	second;
				int32_t	microsecond;
				const char	*tz;
				bool	isnegative;
				stmt->cur->getInputOutputBindDate(
							parametername,
							&year,&month,&day,
							&hour,&minute,&second,
							&microsecond,&tz,
							&isnegative);
				DATE_STRUCT	*ds=
					(DATE_STRUCT *)ob->parametervalue;
				ds->year=year;
				ds->month=month;
				ds->day=day;

				debugPrintf("    year: %d\n",ds->year);
				debugPrintf("    month: %d\n",ds->month);
				debugPrintf("    day: %d\n",ds->day);
				}
				break;
			case SQL_C_TIME:
			case SQL_C_TYPE_TIME:
				{
				debugPrintf("  valuetype: "
					"SQL_C_TIME/SQL_C_TYPE_TIME\n");
				int16_t	year;
				int16_t	month;
				int16_t	day;
				int16_t	hour;
				int16_t	minute;
				int16_t	second;
				int32_t	microsecond;
				const char	*tz;
				bool	isnegative;
				stmt->cur->getInputOutputBindDate(
							parametername,
							&year,&month,&day,
							&hour,&minute,&second,
							&microsecond,&tz,
							&isnegative);
				TIME_STRUCT	*ts=
					(TIME_STRUCT *)ob->parametervalue;
				ts->hour=hour;
				ts->minute=minute;
				ts->second=second;

				debugPrintf("    hour: %d\n",ts->hour);
				debugPrintf("    minute: %d\n",ts->minute);
				debugPrintf("    second: %d\n",ts->second);
				}
				break;
			case SQL_C_TIMESTAMP:
			case SQL_C_TYPE_TIMESTAMP:
				{
				debugPrintf("  valuetype: "
					"SQL_C_TIMESTAMP/"
					"SQL_C_TYPE_TIMESTAMP\n");
				int16_t	year;
				int16_t	month;
				int16_t	day;
				int16_t	hour;
				int16_t	minute;
				int16_t	second;
				int32_t	microsecond;
				const char	*tz;
				bool	isnegative;
				stmt->cur->getInputOutputBindDate(
							parametername,
							&year,&month,&day,
							&hour,&minute,&second,
							&microsecond,&tz,
							&isnegative);
				TIMESTAMP_STRUCT	*ts=
					(TIMESTAMP_STRUCT *)ob->parametervalue;
				ts->year=year;
				ts->month=month;
				ts->day=day;
				ts->hour=hour;
				ts->minute=minute;
				ts->second=second;
				ts->fraction=microsecond*1000;

				debugPrintf("    year: %d\n",ts->year);
				debugPrintf("    month: %d\n",ts->month);
				debugPrintf("    day: %d\n",ts->day);
				debugPrintf("    hour: %d\n",ts->hour);
				debugPrintf("    minute: %d\n",ts->minute);
				debugPrintf("    second: %d\n",ts->second);
				debugPrintf("    fraction: %d\n",ts->fraction);
				}
				break;
			case SQL_C_INTERVAL_YEAR:
			case SQL_C_INTERVAL_MONTH:
			case SQL_C_INTERVAL_DAY:
			case SQL_C_INTERVAL_HOUR:
			case SQL_C_INTERVAL_MINUTE:
			case SQL_C_INTERVAL_SECOND:
			case SQL_C_INTERVAL_YEAR_TO_MONTH:
			case SQL_C_INTERVAL_DAY_TO_HOUR:
			case SQL_C_INTERVAL_DAY_TO_MINUTE:
			case SQL_C_INTERVAL_DAY_TO_SECOND:
			case SQL_C_INTERVAL_HOUR_TO_MINUTE:
			case SQL_C_INTERVAL_HOUR_TO_SECOND:
			case SQL_C_INTERVAL_MINUTE_TO_SECOND:
				debugPrintf("  valuetype: SQL_C_INTERVAL_XXX\n");
				SQLR_ParseInterval(
					(SQL_INTERVAL_STRUCT *)
							ob->parametervalue,
					stmt->cur->getInputOutputBindString(
								parametername),
					stmt->cur->getInputOutputBindLength(
								parametername));
				break;
			//case SQL_C_VARBOOKMARK:
			//	(dup of SQL_C_BINARY)
			/*case SQL_C_BINARY:
				{
				debugPrintf("  valuetype: "
					"SQL_C_BINARY/SQL_C_VARBOOKMARK\n");
				charstring::safeCopy(
					(char *)ob->parametervalue,
					ob->bufferlength,
					stmt->cur->getInputOutputBindBlob(
								parametername),
					stmt->cur->getInputOutputBindLength(
								parametername));
				break;
				}*/
			case SQL_C_BIT:
				{
				debugPrintf("  valuetype: SQL_C_BIT\n");
				const char	*val=
					stmt->cur->getInputOutputBindString(
								parametername);
				((byte_t *)ob->parametervalue)[0]=
					(charstring::contains("YyTt",val) ||
					charstring::convertToInteger(val))?'1':'0';
				}
				break;
			case SQL_C_SBIGINT:
				debugPrintf("  valuetype: SQL_C_SBIGINT\n");
				*((int64_t *)ob->parametervalue)=
				(int64_t)stmt->cur->getInputOutputBindInteger(
								parametername);
				debugPrintf("  value: %lld\n",
					*((int64_t *)ob->parametervalue));
				break;
			case SQL_C_UBIGINT:
				debugPrintf("  valuetype: SQL_C_UBIGINT\n");
				*((uint64_t *)ob->parametervalue)=
				(uint64_t)stmt->cur->getInputOutputBindInteger(
								parametername);
				debugPrintf("  value: %lld\n",
					*((int64_t *)ob->parametervalue));
				break;
			case SQL_C_TINYINT:
			case SQL_C_STINYINT:
				debugPrintf("  valuetype: "
					"SQL_C_TINYINT/SQL_C_STINYINT\n");
				*((char *)ob->parametervalue)=
				(char)stmt->cur->getInputOutputBindInteger(
								parametername);
				break;
			case SQL_C_UTINYINT:
				debugPrintf("  valuetype: SQL_C_UTINYINT\n");
				*((byte_t *)ob->parametervalue)=
				(byte_t)stmt->cur->
						getInputOutputBindInteger(
								parametername);
				break;
			case SQL_C_GUID:
				debugPrintf("  valuetype: SQL_C_GUID\n");
				SQLR_ParseGuid(
					(SQLGUID *)ob->parametervalue,
					stmt->cur->getInputOutputBindString(
								parametername),
					stmt->cur->getInputOutputBindLength(
								parametername));
				break;
			default:
				debugPrintf("  invalue valuetype\n");
				break;
		}

		// for fixed-size types, set the indicator to the type size
		SQLLEN	fixedsize=SQLR_FixedTypeSize(ob->valuetype);
		if (fixedsize && ob->strlen_or_ind) {
			*(ob->strlen_or_ind)=fixedsize;
		}

		// clean up
		delete[] parametername;
	}
	return retval;
}

// copies out the output and input/output parameters of "paramset", keeping
// each parameter's diagnostic record in "recs", or in the statement's
// diagnostic records if "recs" is NULL
static SQLRETURN SQLR_FetchAllOutputBinds(
				STMT *stmt,
				SQLULEN paramset=0,
				singlylinkedlist<diagrecord *> *recs=NULL) {
	debugFunction();

	// keep the records here if there's no list to keep them in
	singlylinkedlist<diagrecord *>	paramdiags;
	paramdiags.setManageValues(true);
	singlylinkedlist<diagrecord *>	*list=(recs)?recs:&paramdiags;

	// this set's records go after the earlier sets' records
	listnode<diagrecord *>	*setprev=list->getLast();

	SQLRETURN	retval=SQLR_FetchOutputBinds(stmt,paramset,
							list,setprev);
	if (retval!=SQL_ERROR) {
		SQLRETURN	ioretval=SQLR_FetchInputOutputBinds(stmt,
							paramset,list,setprev);
		if (ioretval!=SQL_SUCCESS) {
			retval=ioretval;
		}
	}

	if (!recs && paramdiags.getCount()) {
		SQLR_STMTSetDiagRecords(stmt,&paramdiags);
	}
	return retval;
}

static bool SQLR_KeywordAt(const SQLCHAR *text, uint32_t length,
					uint32_t pos, const char *kw) {

	uint32_t	kwlen=charstring::getLength(kw);

	// bail if there isn't enough text left
	if (length-pos<kwlen) {
		return false;
	}

	// case-insensitive keyword match
	if (charstring::compareIgnoringCase(
			(const char *)text+pos,kw,kwlen)) {
		return false;
	}

	// nothing after the keyword, so it can't be part of a
	// longer identifier
	if (length-pos==kwlen) {
		return true;
	}

	// require a non-identifier boundary immediately after the keyword
	// (eg. so that "begin" matches "begin null;" but not "beginning").
	char	next=text[pos+kwlen];
	return !character::isAlphanumeric(next) && next!='_';
}

static void SQLR_SkipWhitespace(const SQLCHAR *text, uint32_t length,
							uint32_t *pos) {
	// advance past whitespace
	while (*pos<length) {
		char	ch=text[*pos];
		if (ch!=' ' && ch!='	' && ch!='\n' && ch!='\r') {
			return;
		}
		(*pos)++;
	}
}

static bool SQLR_IsProceduralSQL(SQLCHAR *statementtext, uint32_t length) {

	uint32_t	i=0;
	SQLR_SkipWhitespace(statementtext,length,&i);

	// BEGIN ... END; or DECLARE ... BEGIN ... END;
	if (SQLR_KeywordAt(statementtext,length,i,"begin") ||
			SQLR_KeywordAt(statementtext,length,i,"declare")) {
		return true;
	}

	// CREATE [OR REPLACE] / ALTER followed (after whitespace) by
	// one of the procedural-SQL object kinds
	bool	isddl=SQLR_KeywordAt(statementtext,length,i,"create");
	if (isddl) {
		i+=6;
	} else if (SQLR_KeywordAt(statementtext,length,i,"alter")) {
		i+=5;
	} else {
		return false;
	}
	SQLR_SkipWhitespace(statementtext,length,&i);

	// optional OR REPLACE (only valid on CREATE)
	if (isddl && SQLR_KeywordAt(statementtext,length,i,"or")) {
		i+=2;
		SQLR_SkipWhitespace(statementtext,length,&i);
		if (SQLR_KeywordAt(statementtext,length,i,"replace")) {
			i+=7;
			SQLR_SkipWhitespace(statementtext,length,&i);
		}
	}

	// procedural-SQL object kinds
	return SQLR_KeywordAt(statementtext,length,i,"procedure") ||
		SQLR_KeywordAt(statementtext,length,i,"function") ||
		SQLR_KeywordAt(statementtext,length,i,"package") ||
		SQLR_KeywordAt(statementtext,length,i,"trigger") ||
		SQLR_KeywordAt(statementtext,length,i,"type");
}

static SQLRETURN SQLR_InputBindParameter(SQLHSTMT statementhandle,
					SQLUSMALLINT parameternumber,
					SQLSMALLINT valuetype,
					SQLSMALLINT parametertype,
					SQLULEN lengthprecision,
					SQLSMALLINT parameterscale,
					SQLPOINTER parametervalue,
					SQLLEN bufferlength,
					SQLLEN *strlen_or_ind);

static SQLRETURN SQLR_OutputBindParameter(SQLHSTMT statementhandle,
					SQLUSMALLINT parameternumber,
					SQLSMALLINT valuetype,
					SQLSMALLINT parametertype,
					SQLULEN lengthprecision,
					SQLSMALLINT parameterscale,
					SQLPOINTER parametervalue,
					SQLLEN bufferlength,
					SQLLEN *strlen_or_ind);

static SQLRETURN SQLR_InputOutputBindParameter(
					SQLHSTMT statementhandle,
					SQLUSMALLINT parameternumber,
					SQLSMALLINT valuetype,
					SQLSMALLINT parametertype,
					SQLULEN lengthprecision,
					SQLSMALLINT parameterscale,
					SQLPOINTER parametervalue,
					SQLLEN bufferlength,
					SQLLEN *strlen_or_ind);

static void SQLR_Bind(STMT *stmt, bool rebindinputs=true, SQLULEN paramset=0) {

	// bail if there are no binds at all
	if (!stmt->inputbinds.getCount() &&
			!stmt->outputbinds.getCount() &&
			!stmt->inputoutputbinds.getCount()) {
		return;
	}

	// get the number of bind variables in the query itself,
	// bail if there are none
	uint16_t	inquerybindcount=stmt->cur->countBindVariables();
	if (!inquerybindcount) {
		return;
	}

	// input binds (skipped on the SQLParamData completion execute,
	// where the application's buffers may be stale - see caller)
	if (rebindinputs) {
		for (listnode<int32_t> *node=
				stmt->inputbinds.getKeys()->getFirst();
							node; node=node->getNext()) {

			// get the bind variable/value
			inputbind	*ib=
				stmt->inputbinds.getValue(node->getValue());

			// skip binds past the query's bind count
			if (ib->parameternumber>inquerybindcount) {
				continue;
			}

			// step to this parameter set's value and indicator
			SQLPOINTER	pv=ib->parametervalue;
			SQLLEN		*ind=ib->strlen_or_ind;
			SQLR_StepParam(stmt,paramset,ib->valuetype,
						ib->bufferlength,&pv,&ind);

			// skip data-at-exec placeholders; data for those
			// parameters is sent later via SQLParamData/SQLPutData
			if (ind &&
				(*ind==SQL_DATA_AT_EXEC ||
				*ind<=SQL_LEN_DATA_AT_EXEC_OFFSET)) {
				continue;
			}

			// bind the variable/value
			SQLR_InputBindParameter((SQLHSTMT)stmt,
						ib->parameternumber,
						ib->valuetype,
						ib->parametertype,
						ib->lengthprecision,
						ib->parameterscale,
						pv,
						ib->bufferlength,
						ind);
		}
	}

	// output binds
	for (listnode<int32_t> *node=
			stmt->outputbinds.getKeys()->getFirst();
						node; node=node->getNext()) {

		// get the bind variable/value
		outputbind	*ob=
			stmt->outputbinds.getValue(node->getValue());

		// skip binds past the query's bind count
		if (ob->parameternumber>inquerybindcount) {
			continue;
		}

		// step to this parameter set's value and indicator
		SQLPOINTER	pv=ob->parametervalue;
		SQLLEN		*ind=ob->strlen_or_ind;
		SQLR_StepParam(stmt,paramset,ob->valuetype,
					ob->bufferlength,&pv,&ind);

		// bind the variable/value
		SQLR_OutputBindParameter((SQLHSTMT)stmt,
					ob->parameternumber,
					ob->valuetype,
					ob->parametertype,
					ob->lengthprecision,
					ob->parameterscale,
					pv,
					ob->bufferlength,
					ind);
	}

	// input/output binds
	for (listnode<int32_t> *node=
			stmt->inputoutputbinds.getKeys()->getFirst();
						node; node=node->getNext()) {

		// get the bind variable/value
		outputbind	*ob=
			stmt->inputoutputbinds.getValue(node->getValue());

		// skip binds past the query's bind count
		if (ob->parameternumber>inquerybindcount) {
			continue;
		}

		// step to this parameter set's value and indicator
		SQLPOINTER	pv=ob->parametervalue;
		SQLLEN		*ind=ob->strlen_or_ind;
		SQLR_StepParam(stmt,paramset,ob->valuetype,
					ob->bufferlength,&pv,&ind);

		// bind the variable/value
		SQLR_InputOutputBindParameter((SQLHSTMT)stmt,
					ob->parameternumber,
					ob->valuetype,
					ob->parametertype,
					ob->lengthprecision,
					ob->parameterscale,
					pv,
					ob->bufferlength,
					ind);
	}
}

static uint32_t SQLR_TrimQuery(SQLCHAR *statementtext, SQLINTEGER textlength) {

	// find the length of the string
	uint32_t	length=0;
	if (textlength==SQL_NTS) {
		length=charstring::getLength((const char *)statementtext);
	} else {
		length=textlength;
	}

	// bail if the length is 0
	if (!textlength) {
		return 0;
	}

	// strip trailing whitespace, and the trailing ';' too, but not for
	// procedural-SQL blocks, which need their terminating "end;"
	bool	proceduralsql=SQLR_IsProceduralSQL(statementtext,length);
	for (;;) {
		char	ch=statementtext[length-1];
		bool	trim=(ch==' ' || ch=='	' ||
					ch=='\n' || ch=='\r' ||
					(ch==';' && !proceduralsql));
		if (!trim) {
			return length;
		}
		length--;
		if (length==0) {
			return length;
		}
	}
}

static void SQLR_SetResultSetBufferSize(STMT *stmt) {

	// The execute buffers the first block of rows itself, so the buffer
	// size has to be set before the execute rather than only in
	// SQLR_Fetch(), which runs after it.  Otherwise the first query that
	// a statement handle runs buffers the entire result set, which runs
	// the backend cursor off the end of its rows, leaving a positioned
	// update or delete against the cursor name (see SQLSetCursorName())
	// with no current row to work with.
	uint64_t	rows=(stmt->rowarraysize>stmt->rowsetsize)?
					stmt->rowarraysize:stmt->rowsetsize;
	debugPrintf("  result set buffer size: %lld\n",(long long)rows);
	stmt->cur->setResultSetBufferSize(rows);
}

// returns false if any of "binds" that column-wise stepping would have to step
// has no element size to step by
static bool SQLR_OutputElementSizesValid(
				dictionary<int32_t,outputbind *> *binds,
				uint16_t inquerybindcount) {

	for (listnode<int32_t> *node=binds->getKeys()->getFirst();
						node; node=node->getNext()) {

		outputbind	*ob=binds->getValue(node->getValue());

		// skip binds past the query's bind count,
		// and binds with no value array to step
		if (ob->parameternumber>inquerybindcount ||
						!ob->parametervalue) {
			continue;
		}

		if (SQLR_ParamElementSize(ob->valuetype,ob->bufferlength)<=0) {
			debugPrintf("  parameter %d has no element size\n",
						(int)ob->parameternumber);
			return false;
		}
	}
	return true;
}

// returns false if any parameter that column-wise stepping would have to step
// has no element size to step by
static bool SQLR_ParamElementSizesValid(STMT *stmt) {

	uint16_t	inquerybindcount=stmt->cur->countBindVariables();

	for (listnode<int32_t> *node=stmt->inputbinds.getKeys()->getFirst();
						node; node=node->getNext()) {

		inputbind	*ib=stmt->inputbinds.getValue(node->getValue());

		// skip binds past the query's bind count,
		// and binds with no value array to step
		if (ib->parameternumber>inquerybindcount ||
						!ib->parametervalue) {
			continue;
		}

		if (SQLR_ParamElementSize(ib->valuetype,ib->bufferlength)<=0) {
			debugPrintf("  parameter %d has no element size\n",
						(int)ib->parameternumber);
			return false;
		}
	}
	return SQLR_OutputElementSizesValid(&stmt->outputbinds,
							inquerybindcount) &&
		SQLR_OutputElementSizesValid(&stmt->inputoutputbinds,
							inquerybindcount);
}

static SQLRETURN SQLR_ExecuteParamSets(STMT *stmt, bool rebindinputs) {
	debugFunction();

	// A character or binary parameter bound with a BufferLength of 0 is
	// legal for a single execute, but column-wise stepping walks each
	// value array by the parameter's own element size, so a 0 there would
	// quietly run every set against element 0 instead.
	if (!stmt->parambindtype && !SQLR_ParamElementSizesValid(stmt)) {
		SQLR_STMTSetError(stmt,
			"Invalid string or buffer length",0,"HY090");
		return SQL_ERROR;
	}

	stmt->arrayexecuted=true;
	stmt->arrayaffectedrows=0;

	SQLULEN		processed=0;
	SQLRETURN	retval=SQL_SUCCESS;
	singlylinkedlist<diagrecord *>	setdiags;
	setdiags.setManageValues(true);

	debugPrintf("  paramset size: %lld\n",(uint64_t)stmt->paramsetsize);

	for (SQLULEN i=0; i<stmt->paramsetsize; i++) {

		debugPrintf("  paramset %lld...\n",(uint64_t)i);

		// rebind this set's values and run the query
		SQLR_Bind(stmt,rebindinputs,i);

		SQLR_SetResultSetBufferSize(stmt);

		bool	result=stmt->cur->executeQuery();

		// the statement has been executed
		stmt->executed=true;
		stmt->nodata=false;

		// get the output values, or the error
		SQLRETURN	setresult=SQL_ERROR;
		if (result) {
			stmt->arrayaffectedrows+=stmt->cur->affectedRows();
			setresult=SQLR_FetchAllOutputBinds(stmt,i,&setdiags);
		} else {
			debugPrintf("  error\n");
			SQLR_STMTSetError(stmt,stmt->cur->errorMessage(),
						stmt->cur->errorNumber(),
						stmt->cur->errorSqlState());

			// keep the set's diagnostic record, record numbers
			// are SQLSMALLINTs so keep 32767 at most
			if (setdiags.getCount()<32767) {
				diagrecord	*rec=
					SQLR_STMTTakeDiagRecord(stmt,i+1,
						SQL_COLUMN_NUMBER_UNKNOWN);
				if (rec) {
					setdiags.append(rec);
				}
			}
		}

		// set this set's status
		#if (ODBCVER >= 0x0300)
		if (stmt->paramstatusptr) {
			stmt->paramstatusptr[i]=
				(setresult==SQL_ERROR)?SQL_PARAM_ERROR:
				(setresult==SQL_SUCCESS_WITH_INFO)?
						SQL_PARAM_SUCCESS_WITH_INFO:
						SQL_PARAM_SUCCESS;
		}
		#endif

		// a failed set counts as processed too, otherwise
		// the app never looks at its status entry
		processed++;

		if (setresult==SQL_SUCCESS_WITH_INFO) {
			retval=SQL_SUCCESS_WITH_INFO;
		}

		// handle error
		if (setresult==SQL_ERROR) {
			retval=SQL_ERROR;

			// flag the sets that were never attempted
			#if (ODBCVER >= 0x0300)
			if (stmt->paramstatusptr) {
				for (SQLULEN j=i+1;
					j<stmt->paramsetsize; j++) {
					stmt->paramstatusptr[j]=
							SQL_PARAM_UNUSED;
				}
			}
			#endif
			break;
		}
	}

	if (setdiags.getCount()) {
		SQLR_STMTSetDiagRecords(stmt,&setdiags);
	}

	// set the number of sets of input binds that were processed
	if (stmt->paramsprocessed) {
		*(stmt->paramsprocessed)=processed;
	}

	debugPrintf("  paramsets processed: %lld\n",(uint64_t)processed);
	debugPrintf("  affected rows: %lld\n",stmt->arrayaffectedrows);

	return retval;
}

static SQLRETURN SQLR_SQLExecDirect(SQLHSTMT statementhandle,
						SQLCHAR *statementtext,
						SQLINTEGER textlength) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// trim query
	uint32_t	statementtextlength=SQLR_TrimQuery(
						statementtext,textlength);
	#ifdef DEBUG_MESSAGES
	stringbuffer	debugstr;
	debugstr.append(statementtext,statementtextlength);
	debugPrintf("  statement: \"%s\" (%d)\n",
			debugstr.getString(),(int)statementtextlength);
	#endif

	// prepare the query
	stmt->cur->prepareQuery((const char *)statementtext,
					statementtextlength);

	// apply the stashed binds
	SQLR_Bind(stmt);

	// defer execution if there are any data-at-exec binds
	if (stmt->dataatexec) {
		debugPrintf("  data-at-exec detected, deferring execution\n");
		stmt->dataatexecstatement=NULL;
		stmt->dataatexecstatementlength=0;
		return SQL_NEED_DATA;
	}

	// reinit row indices
	stmt->currentfetchrow=0;
	stmt->currentstartrow=0;
	stmt->currentgetdatarow=0;

	// clear the error
	SQLR_STMTClearError(stmt);

	// run the query once per parameter set if an array was bound
	stmt->arrayexecuted=false;
	if (stmt->paramsetsize>1) {
		return SQLR_ExecuteParamSets(stmt,true);
	}

	// set the result set buffer size
	SQLR_SetResultSetBufferSize(stmt);

	// execute the prepared query
	bool	result=stmt->cur->executeQuery();

	// the statement has been executed
	stmt->executed=true;
	stmt->nodata=false;

	// handle success
	if (result) {
		debugPrintf("  success\n");
		return SQLR_FetchAllOutputBinds(stmt);
	}

	// handle error
	debugPrintf("  error\n");
	SQLR_STMTSetError(stmt,stmt->cur->errorMessage(),
				stmt->cur->errorNumber(),
				stmt->cur->errorSqlState());
	return SQL_ERROR;
}

SQLRETURN SQL_API SQLExecDirect(SQLHSTMT statementhandle,
					SQLCHAR *statementtext,
					SQLINTEGER textlength) {
	debugFunction();
	return SQLR_SQLExecDirect(statementhandle,statementtext,textlength);
}

static SQLRETURN SQLR_SQLExecute(SQLHSTMT statementhandle,
						bool rebindinputs=true) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// apply the stashed binds
	SQLR_Bind(stmt,rebindinputs);

	// defer execution if there are any data-at-exec binds
	if (stmt->dataatexec) {
		debugPrintf("  data-at-exec detected, deferring execution\n");
		stmt->dataatexecstatement=NULL;
		stmt->dataatexecstatementlength=0;
		return SQL_NEED_DATA;
	}

	// don't actually do anything if the statement
	// was already executed by SQLNumResultCols
	if (stmt->executedbynumresultcols) {
		debugPrintf("  already executed by SQLNumResultCols...\n");
		stmt->executedbynumresultcols=false;
		return stmt->executedbynumresultcolsresult;
	}

	// reinit row indices
	stmt->currentfetchrow=0;
	stmt->currentstartrow=0;
	stmt->currentgetdatarow=0;

	// clear the error
	SQLR_STMTClearError(stmt);

	// Run the query once per parameter set if an array was bound.  The
	// rebindinputs test keeps the SQLParamData() completion execute out of
	// this; data-at-exec sends one set of values and must execute once.
	stmt->arrayexecuted=false;
	if (rebindinputs && stmt->paramsetsize>1) {
		return SQLR_ExecuteParamSets(stmt,rebindinputs);
	}

	// set the result set buffer size
	SQLR_SetResultSetBufferSize(stmt);

	// run the query
	bool	result=stmt->cur->executeQuery();

	// the statement has been executed
	stmt->executed=true;
	stmt->nodata=false;

	// handle success
	if (result) {

		// set the number of sets of input binds that were processed
		// (always 1 here; SQLR_ExecuteParamSets() handles the case
		// where an array of parameter sets was bound)
		if (stmt->paramsprocessed) {
			*(stmt->paramsprocessed)=1;
		}

		return SQLR_FetchAllOutputBinds(stmt);
	}

	// handle error
	SQLR_STMTSetError(stmt,stmt->cur->errorMessage(),
				stmt->cur->errorNumber(),
				stmt->cur->errorSqlState());
	return SQL_ERROR;
}

SQLRETURN SQL_API SQLExecute(SQLHSTMT statementhandle) {
	debugFunction();
	return SQLR_SQLExecute(statementhandle);
}

static SQLRETURN SQLR_SQLSetPos(SQLHSTMT statementhandle,
					SQLSETPOSIROW irow,
					SQLUSMALLINT foption,
					SQLUSMALLINT flock);

static SQLRETURN SQLR_SQLGetData(SQLHSTMT statementhandle,
					SQLUSMALLINT columnnumber,
					SQLSMALLINT targettype,
					SQLPOINTER targetvalue,
					SQLLEN bufferlength,
					SQLLEN *strlen_or_ind);

// what SQL_DIAG_SQLSTATE answers, falling back the same way
// SQLR_SQLGetDiagRec does, so the two agree - backends that supply no
// sqlstate leave it empty
static const char *diagFieldSqlState(const char *sqlstate,
					const char *error);

static diagrecord *SQLR_STMTTakeDiagRecord(STMT *stmt,
						SQLLEN rownumber,
						SQLINTEGER columnnumber) {

	if (!charstring::compare(
			diagFieldSqlState(stmt->sqlstate,stmt->error),
			"00000")) {
		return NULL;
	}

	diagrecord	*rec=new diagrecord;
	rec->error=stmt->error;
	stmt->error=NULL;
	rec->errn=stmt->errn;
	charstring::copy(rec->sqlstate,stmt->sqlstate);
	rec->rownumber=rownumber;
	rec->columnnumber=columnnumber;

	// clear it, so a column that fails without
	// setting a record doesn't get this one too
	SQLR_STMTSetError(stmt,NULL,0,"00000");
	return rec;
}

static void SQLR_STMTSetDiagRecords(STMT *stmt,
					singlylinkedlist<diagrecord *> *recs) {

	// free the old records, record 1 also goes in the single record
	diagrecord	*first=recs->getFirst()->getValue();
	SQLR_STMTSetError(stmt,first->error,first->errn,first->sqlstate);

	stmt->diagrecordcount=recs->getCount();
	stmt->diagrecords=new diagrecord[stmt->diagrecordcount];
	SQLSMALLINT	i=0;
	for (listnode<diagrecord *> *node=recs->getFirst();
					node; node=node->getNext()) {
		stmt->diagrecords[i++]=*(node->getValue());
	}
}

static SQLRETURN SQLR_Fetch(SQLHSTMT statementhandle,
					SQLULEN *pcrow,
					SQLUSMALLINT *rgfrowstatus,
					uint64_t rowstofetch) {
	debugFunction();

	// no need to validate stmt, the various functions that call
	// SQLR_Fetch have already validated it
	STMT	*stmt=(STMT *)statementhandle;

	// clear the error
	SQLR_STMTClearError(stmt);

	// set the result set buffer size
	// (the execute set it too, but the row array/rowset size can change
	// between fetches)
	stmt->cur->setResultSetBufferSize(rowstofetch);

	// fetch the row(s)
	debugPrintf("  currentfetchrow : %lld\n",stmt->currentfetchrow);
	SQLRETURN	fetchresult=
			(stmt->cur->getRow(stmt->currentfetchrow))?
					SQL_SUCCESS:SQL_NO_DATA_FOUND;

	// Determine the number of rows that were actually fetched.
	uint64_t	rowsfetched=0;
	if (fetchresult==SQL_NO_DATA_FOUND) {
		stmt->nodata=true;
	} else {
		uint64_t	firstrowindex=stmt->cur->firstRowIndex();
		uint64_t	rowcount=stmt->cur->rowCount();
		uint64_t	lastrowindex=(rowcount)?rowcount-1:0;
		uint64_t	bufferedrowcount=lastrowindex-firstrowindex+1;
		rowsfetched=(firstrowindex==stmt->currentfetchrow)?
							bufferedrowcount:0;
		debugPrintf("  firstrowindex   : %lld\n",firstrowindex);
		debugPrintf("  rowcount        : %lld\n",rowcount);
		debugPrintf("  lastrowindex    : %lld\n",lastrowindex);
		debugPrintf("  bufferedrowcount: %lld\n",bufferedrowcount);
	}

	debugPrintf("  rowstofetch: %lld\n",rowstofetch);
	debugPrintf("  rowsfetched: %lld\n",rowsfetched);

	// update fetched row counter
	if (pcrow) {
		*pcrow=rowsfetched;
	}

	// update row statuses
	if (rgfrowstatus) {
		for (SQLULEN i=0; i<rowstofetch; i++) {
			rgfrowstatus[i]=(i<rowsfetched)?
						SQL_ROW_SUCCESS:SQL_ROW_NOROW;
		}
	}

	// reinit column positions
	uint32_t	colcount=stmt->cur->colCount();
	delete[] stmt->coloffsets;
	stmt->coloffsets=new uint64_t[rowsfetched*colcount];
	for (uint64_t i=0; i<rowsfetched*colcount; i++) {
		stmt->coloffsets[i]=0;
	}

	// bail here if no data was found
	if (fetchresult==SQL_NO_DATA_FOUND) {
		debugPrintf("  NO DATA FOUND\n");
		return fetchresult;
	}

	// Update the "start row" (the index of the first row of the block of
	// rows that was just fetched).  If we end up calling SQLR_SQLSetPos()
	// below will, then it will need this to be set correctly here.
	stmt->currentstartrow=stmt->currentfetchrow;

	// update column binds (if we have any)
	uint64_t	errorrows=0;
	uint64_t	inforows=0;
	singlylinkedlist<diagrecord *>	rowdiags;
	rowdiags.setManageValues(true);
	if (stmt->fieldlist.getCount()) {

		for (uint64_t row=0; row<rowsfetched; row++) {

			// set the position within the block
			// of rows that we just fetched
			SQLR_SQLSetPos(statementhandle,row+1,SQL_POSITION,0);

			SQLRETURN	rowresult=SQL_SUCCESS;
			listnode<diagrecord *>	*rowprev=rowdiags.getLast();
			for (uint32_t index=0; index<colcount; index++) {

				// get the bound field, if this
				// field isn't bound, move on
				FIELD	*field=NULL;
				if (!stmt->fieldlist.getValue(index,&field)) {
					continue;
				}

				// handle the targetvalue
				byte_t	*targetvalue=NULL;
				if (field->targetvalue) {
					targetvalue=
					((byte_t *)field->targetvalue)+
					(field->bufferlength*row);
				}

				// handle the strlen_or_ind
				SQLLEN	*strlen_or_ind=NULL;
				if (field->strlen_or_ind) {
					strlen_or_ind=
					&(field->strlen_or_ind[row]);
				}

				// get the data into the bound column
				SQLRETURN	getdataresult=
					SQLR_SQLGetData(
						statementhandle,
						index+1,
						field->targettype,
						targetvalue,
						field->bufferlength,
						strlen_or_ind);
				if (getdataresult==SQL_SUCCESS ||
						getdataresult==SQL_NO_DATA) {
					continue;
				}

				// keep the column's diagnostic record,
				// record numbers are SQLSMALLINTs so
				// keep 32767 at most
				diagrecord	*rec=NULL;
				if (rowdiags.getCount()<32767) {
					rec=SQLR_STMTTakeDiagRecord(stmt,
								row+1,index+1);
				}

				if (getdataresult==SQL_SUCCESS_WITH_INFO) {
					rowresult=SQL_SUCCESS_WITH_INFO;
					if (rec) {
						rowdiags.append(rec);
					}
				} else {
					// the error goes ahead of the
					// row's warnings
					rowresult=SQL_ERROR;
					if (rec && rowprev) {
						rowdiags.insertAfter(
								rowprev,rec);
					} else if (rec) {
						rowdiags.prepend(rec);
					}
					break;
				}
			}

			// set the row's status, a failed row
			// doesn't stop the rest of the rowset
			if (rowresult==SQL_ERROR) {
				errorrows++;
				if (rgfrowstatus) {
					rgfrowstatus[row]=SQL_ROW_ERROR;
				}
			} else if (rowresult==SQL_SUCCESS_WITH_INFO) {
				inforows++;
				if (rgfrowstatus) {
					rgfrowstatus[row]=
						SQL_ROW_SUCCESS_WITH_INFO;
				}
			}
		}
	}

	if (rowdiags.getCount()) {
		SQLR_STMTSetDiagRecords(stmt,&rowdiags);
	}

	// the fetch fails only if every row failed
	if (errorrows && errorrows==rowsfetched) {
		fetchresult=SQL_ERROR;
	} else if (errorrows || inforows) {
		fetchresult=SQL_SUCCESS_WITH_INFO;
	}

	// update the "fetch row"
	// (the index of the row that the next call to this function
	// will call getRow() on to fetch the next block of rows)
	stmt->currentfetchrow=stmt->currentfetchrow+rowsfetched;

	// Update the "get data row" (the index of the row that the next call
	// to SQLGetData() will operate on).  If we ended up calling
	// SQLR_SQLSetPos() above, then it will have modified this value, and
	// we need to reset it here so future calls to SQLSetPos()/SQLGetData()
	// will work as expected.
	stmt->currentgetdatarow=stmt->currentstartrow;

	debugPrintf("  currentstartrow  : %lld\n",stmt->currentstartrow);
	debugPrintf("  currentfetchrow  : %lld\n",stmt->currentfetchrow);
	debugPrintf("  currentgetdatarow: %lld\n",stmt->currentgetdatarow);

	// At this point:
	//
	// currentstartrow is set to the index of the first row of this block
	// of rows.
	//
	// currentfetchrow is set to the index of the first row of the next
	// block of rows.
	//
	// currentgetdatarow is also set to the index of the first row of this
	// block of rows.  This may not seem correct, but it is.  This allows
	// SQLGetData to be used to re-fetch fields, starting with the first
	// one in the row.  SQLSetPos can be used to get fields from the other
	// rows.

	return fetchresult;
}

SQLRETURN SQL_API SQLFetch(SQLHSTMT statementhandle) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	SQLULEN	localrowsfetched;
	SQLRETURN	retval=SQLR_Fetch(statementhandle,
						&localrowsfetched,
						stmt->rowstatusptr,
						stmt->rowarraysize);
	if (stmt->rowsfetchedptr) {
		*stmt->rowsfetchedptr=localrowsfetched;
	}
	return retval;
}

SQLRETURN SQL_API SQLFetchScroll(SQLHSTMT statementhandle,
					SQLSMALLINT fetchorientation,
					SQLLEN fetchoffset) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// for now we only support SQL_FETCH_NEXT
	if (fetchorientation!=SQL_FETCH_NEXT) {
		debugPrintf("  invalid fetchorientation\n");
		SQLR_STMTSetError(stmt,NULL,0,"HY106");
		return SQL_ERROR;
	}

	SQLULEN	localrowsfetched=0;
	SQLRETURN	retval=SQLR_Fetch(statementhandle,
						&localrowsfetched,
						stmt->rowstatusptr,
						stmt->rowarraysize);
	if (stmt->rowsfetchedptr) {
		*stmt->rowsfetchedptr=localrowsfetched;
	}
	return retval;
}

static SQLRETURN SQLR_SQLFreeHandle(SQLSMALLINT handletype, SQLHANDLE handle);

SQLRETURN SQL_API SQLFreeConnect(SQLHDBC connectionhandle) {
	debugFunction();
	return SQLR_SQLFreeHandle(SQL_HANDLE_DBC,connectionhandle);
}

SQLRETURN SQL_API SQLFreeEnv(SQLHENV environmenthandle) {
	debugFunction();
	return SQLR_SQLFreeHandle(SQL_HANDLE_ENV,environmenthandle);
}

static SQLRETURN SQLR_SQLFreeHandle(SQLSMALLINT handletype, SQLHANDLE handle) {
	debugFunction();

	switch (handletype) {
		case SQL_HANDLE_ENV:
			{
			debugPrintf("  handletype: SQL_HANDLE_ENV\n");
			ENV	*env=(ENV *)handle;
			if (handle==SQL_NULL_HENV || !env) {
				debugPrintf("  NULL env handle\n");
				return SQL_INVALID_HANDLE;
			}
			env->connlist.clear();
			delete[] env->error;
			delete env;
			return SQL_SUCCESS;
			}
		case SQL_HANDLE_DBC:
			{
			debugPrintf("  handletype: SQL_HANDLE_DBC\n");
			CONN	*conn=(CONN *)handle;
			if (handle==SQL_NULL_HANDLE || !conn || !conn->con) {
				if (!conn) {
					debugPrintf("  NULL conn handle\n");
				} else {
					debugPrintf("  NULL conn->con "
								"handle\n");
				}
				return SQL_INVALID_HANDLE;
			}
			conn->env->connlist.removeAll(conn);
			conn->stmtlist.clear();
			delete conn->con;
			delete[] conn->error;
			delete conn;
			return SQL_SUCCESS;
			}
		case SQL_HANDLE_STMT:
			{
			debugPrintf("  handletype: SQL_HANDLE_STMT\n");
			STMT	*stmt=(STMT *)handle;
			if (handle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
				debugPrintf("  NULL stmt handle\n");
				return SQL_INVALID_HANDLE;
			}
			stmt->conn->stmtlist.removeAll(stmt);
			delete stmt->improwdesc;
			delete stmt->impparamdesc;
			delete[] stmt->coloffsets;
			delete[] stmt->error;
			SQLR_STMTFreeDiagRecords(stmt);
			delete[] stmt->name;
			delete stmt->cur;
			delete stmt;
			return SQL_SUCCESS;
			}
		case SQL_HANDLE_DESC:
			debugPrintf("  handletype: SQL_HANDLE_DESC\n");
			// only implicit descriptors are exposed (via the
			// SQL_ATTR_{APP,IMP}_{ROW,PARAM}_DESC stmt attrs);
			// per spec those can't be explicitly freed (HY017)
			return SQL_ERROR;
		default:
			debugPrintf("  invalid handletype\n");
			return SQL_ERROR;
	}
}

SQLRETURN SQL_API SQLFreeHandle(SQLSMALLINT handletype, SQLHANDLE handle) {
	debugFunction();
	return SQLR_SQLFreeHandle(handletype,handle);
}

SQLRETURN SQL_API SQLFreeStmt(SQLHSTMT statementhandle, SQLUSMALLINT option) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	switch (option) {
		case SQL_CLOSE:
			debugPrintf("  option: SQL_CLOSE\n");
			return SQLR_SQLCloseCursor(statementhandle);
		case SQL_DROP:
			debugPrintf("  option: SQL_DROP\n");
			return SQLR_SQLFreeHandle(SQL_HANDLE_STMT,
						(SQLHANDLE)statementhandle);
		case SQL_UNBIND:
			debugPrintf("  option: SQL_UNBIND\n");
			stmt->fieldlist.clear();
			return SQL_SUCCESS;
		case SQL_RESET_PARAMS:
			debugPrintf("  option: SQL_RESET_PARAMS\n");
			SQLR_ResetParams(stmt);
			return SQL_SUCCESS;
		default:
			debugPrintf("  invalid option\n");
			return SQL_ERROR;
	}
}

static SQLRETURN SQLR_SQLGetConnectAttr(SQLHDBC connectionhandle,
					SQLINTEGER attribute,
					SQLPOINTER value,
					SQLINTEGER bufferlength,
					SQLINTEGER *stringlength) {
	debugFunction();

	CONN	*conn=(CONN *)connectionhandle;
	if (connectionhandle==SQL_NULL_HANDLE || !conn || !conn->con) {
		if (!conn) {
			debugPrintf("  NULL conn handle\n");
		} else {
			debugPrintf("  NULL conn->con handle\n");
		}
		return SQL_INVALID_HANDLE;
	}

	union {
		const char	*strval;
		SQLUINTEGER	uintval;
		SQLPOINTER	ptrval;
	} val;
	int16_t	type=-1;

	switch (attribute) {
		case SQL_ACCESS_MODE:
			debugPrintf("  attribute: SQL_ACCESS_MODE\n");
			val.uintval=conn->attraccessmode;
			type=1;
			break;
		case SQL_AUTOCOMMIT:
			debugPrintf("  attribute: SQL_AUTOCOMMIT\n");
			val.uintval=(conn->con->getAutoCommit())?
						SQL_AUTOCOMMIT_ON:
						SQL_AUTOCOMMIT_OFF;
			type=1;
			break;
		case SQL_LOGIN_TIMEOUT:
			debugPrintf("  attribute: SQL_LOGIN_TIMEOUT\n");
			val.uintval=conn->attrlogintimeout;
			type=1;
			break;
		case SQL_OPT_TRACE:
			debugPrintf("  attribute: SQL_OPT_TRACE\n");
			val.uintval=conn->attropttrace;
			type=1;
			break;
		case SQL_OPT_TRACEFILE:
			debugPrintf("  attribute: SQL_OPT_TRACEFILE\n");
			val.strval=conn->attropttracefile;
			type=0;
			break;
		case SQL_TRANSLATE_DLL:
			debugPrintf("  attribute: SQL_TRANSLATE_DLL\n");
			val.strval=conn->attrtranslatedll;
			type=0;
			break;
		case SQL_TRANSLATE_OPTION:
			debugPrintf("  attribute: SQL_TRANSLATE_OPTION\n");
			val.uintval=conn->attrtranslateoption;
			type=1;
			break;
		case SQL_TXN_ISOLATION:
			debugPrintf("  attribute: SQL_TXN_ISOLATION\n");
			if (!SQLR_GetIsolationLevel(
					connectionhandle,&(val.uintval))) {
				SQLR_CONNSetError(conn,
					conn->con->errorMessage(),
					conn->con->errorNumber(),
					conn->con->errorSqlState());
				debugPrintf("  failed\n");
				return SQL_ERROR;
			}
			type=1;
			break;
		//case SQL_ATTR_CURRENT_CATALOG:
		//	(dup of SQL_CURRENT_QUALIFIER)
		case SQL_CURRENT_QUALIFIER:
			debugPrintf("  attribute: SQL_CURRENT_QUALIFIER/"
						"SQL_ATTR_CURRENT_CATALOG\n");
			val.strval=(conn->attrcurrentcatalog[0])?
					conn->attrcurrentcatalog:
					conn->con->getCurrentDatabase();
			type=0;
			break;
		case SQL_ODBC_CURSORS:
			debugPrintf("  attribute: SQL_ODBC_CURSORS\n");
			val.uintval=conn->attrodbccursors;
			type=1;
			break;
		case SQL_QUIET_MODE:
			debugPrintf("  attribute: SQL_QUIET_MODE\n");
			val.ptrval=conn->attrquietmode;
			type=2;
			break;
		case SQL_PACKET_SIZE:
			debugPrintf("  attribute: SQL_PACKET_SIZE\n");
			val.uintval=conn->attrpacketsize;
			type=1;
			break;
	#if (ODBCVER >= 0x0300)
		case SQL_ATTR_CONNECTION_TIMEOUT:
			debugPrintf("  attribute: "
					"SQL_ATTR_CONNECTION_TIMEOUT\n");
			val.uintval=
				(SQLUINTEGER)conn->con->
						getConnectTimeoutSeconds();
			type=1;
			break;
		case SQL_ATTR_CONNECTION_DEAD:
			debugPrintf("  attribute: "
					"SQL_ATTR_CONNECTION_DEAD\n");
			val.uintval=(conn->con && conn->con->ping())?
						SQL_CD_FALSE:SQL_CD_TRUE;
			type=1;
			break;
		case SQL_ATTR_ASYNC_ENABLE:
			debugPrintf("  attribute: SQL_ATTR_ASYNC_ENABLE\n");
			val.uintval=conn->attrasyncenable;
			type=1;
			break;
		case SQL_ATTR_DISCONNECT_BEHAVIOR:
			debugPrintf("  attribute: "
					"SQL_ATTR_DISCONNECT_BEHAVIOR\n");
			val.uintval=conn->attrdisconnectbehavior;
			type=1;
			break;
		case SQL_ATTR_ENLIST_IN_DTC:
			debugPrintf("  attribute: SQL_ATTR_ENLIST_IN_DTC\n");
			val.ptrval=conn->attrenlistindtc;
			type=2;
			break;
		case SQL_ATTR_ENLIST_IN_XA:
			debugPrintf("  attribute: SQL_ATTR_ENLIST_IN_XA\n");
			val.ptrval=conn->attrenlistinxa;
			type=2;
			break;
		case SQL_ATTR_AUTO_IPD:
			debugPrintf("  attribute: SQL_ATTR_AUTO_IPD\n");
			val.uintval=conn->attrautoipd;
			type=1;
			break;
		case SQL_ATTR_METADATA_ID:
			debugPrintf("  attribute: SQL_ATTR_METADATA_ID\n");
			// sqlrelay's catalog functions always pattern-match,
			// so they're always operating in SQL_FALSE mode
			val.uintval=SQL_FALSE;
			type=1;
			break;
	#endif
	#if defined(SQL_ATTR_ANSI_APP)
		case SQL_ATTR_ANSI_APP:
			debugPrintf("  attribute: SQL_ATTR_ANSI_APP\n");
			val.uintval=conn->attransiapp;
			type=1;
			break;
	#endif
	#if defined(SQL_ATTR_RESET_CONNECTION)
		case SQL_ATTR_RESET_CONNECTION:
			debugPrintf("  attribute: "
					"SQL_ATTR_RESET_CONNECTION\n");
			val.uintval=conn->attrresetconnection;
			type=1;
			break;
	#endif
	#if defined(SQL_ATTR_ASYNC_DBC_FUNCTIONS_ENABLE)
		case SQL_ATTR_ASYNC_DBC_FUNCTIONS_ENABLE:
			debugPrintf("  attribute: "
				"SQL_ATTR_ASYNC_DBC_FUNCTIONS_ENABLE\n");
			val.uintval=conn->attrasyncdbcfunctionsenable;
			type=1;
			break;
	#endif
	#if defined(SQL_ATTR_DRIVER_THREADING)
		case SQL_ATTR_DRIVER_THREADING:
			debugPrintf("  attribute: "
					"SQL_ATTR_DRIVER_THREADING\n");
			val.uintval=conn->attrdriverthreading;
			type=1;
			break;
	#endif
	#if defined(SQL_ATTR_DBC_INFO_TOKEN)
		case SQL_ATTR_DBC_INFO_TOKEN:
			debugPrintf("  attribute: SQL_ATTR_DBC_INFO_TOKEN\n");
			val.ptrval=conn->attrdbcinfotoken;
			type=2;
			break;
	#endif
		default:
			debugPrintf("  invalid attribute: %d\n",attribute);
			SQLR_ConnSetOptionalFeatureNotImplementedError(conn);
			return SQL_ERROR;
	}


	// copy out the value and length
	SQLSMALLINT	valuelength=0;
	switch (type) {
		case -1:
			debugPrintf("  (not copying out any value)\n");
			break;
		case 0:
			debugPrintf("  strval: %s\n",val.strval);
			valuelength=charstring::getLength(val.strval);
			debugPrintf("  bufferlength: %d\n",(int)bufferlength);
			if (value && bufferlength) {

				charstring::safeCopy((char *)value,
							bufferlength,
							val.strval);

				// make sure to null-terminate
				// (even if data has to be truncated)
				((char *)value)[bufferlength-1]='\0';

				if (valuelength>bufferlength) {
					debugPrintf("  WARNING! valuelength>"
							"bufferlength\n");
				}
			} else {
				if (!value) {
					debugPrintf("  NULL value "
						"(not copying out strval)\n");
				}
				if (!bufferlength) {
					debugPrintf("  0 bufferlength "
						"(not copying out strval)\n");
				}
			}
			break;
		case 1:
			debugPrintf("  uintval: %d\n",val.uintval);
			valuelength=sizeof(SQLUINTEGER);
			if (value) {
				*((SQLUINTEGER *)value)=val.uintval;
			} else {
				debugPrintf("  NULL value "
						"(not copying out uintval)\n");
			}
			break;
		case 2:
			debugPrintf("  ptrval: %p\n",val.ptrval);
			valuelength=sizeof(SQLPOINTER);
			if (value) {
				*((SQLPOINTER *)value)=val.ptrval;
			} else {
				debugPrintf("  NULL value "
						"(not copying out ptrval)\n");
			}
			break;
	}
	debugPrintf("  valuelength: %d\n",(int)valuelength);
	if (stringlength) {
		*stringlength=valuelength;
	} else {
		debugPrintf("  NULL stringlength "
					"(not copying out valuelength)\n");
	}

	return SQL_SUCCESS;
}

SQLRETURN SQL_API SQLGetConnectAttr(SQLHDBC connectionhandle,
					SQLINTEGER attribute,
					SQLPOINTER value,
					SQLINTEGER bufferlength,
					SQLINTEGER *stringlength) {
	debugFunction();
	return SQLR_SQLGetConnectAttr(connectionhandle,attribute,
					value,bufferlength,stringlength);
}

SQLRETURN SQL_API SQLGetConnectOption(SQLHDBC connectionhandle,
					SQLUSMALLINT option,
					SQLPOINTER value) {
	debugFunction();
	return SQLR_SQLGetConnectAttr(connectionhandle,option,value,256,NULL);
}

SQLRETURN SQL_API SQLGetCursorName(SQLHSTMT statementhandle,
					SQLCHAR *cursorname,
					SQLSMALLINT bufferlength,
					SQLSMALLINT *namelength) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	if (!stmt->name) {
		stmt->name=charstring::parseNumber(stmtid);
		stmtid++;
	}
	if (cursorname) {
		charstring::safeCopy((char *)cursorname,
					bufferlength,stmt->name);
	}
	if (namelength) {
		*namelength=charstring::getLength(stmt->name);
	}

	return SQL_SUCCESS;
}

static void SQLR_ParseDate(DATE_STRUCT *ds, const char *value) {

	// result variables
	int16_t	year=-1;
	int16_t	month=-1;
	int16_t	day=-1;
	int16_t	hour=-1;
	int16_t	minute=-1;
	int16_t	second=-1;
	int32_t	usec=-1;
	bool	isnegative=false;

	// get day/month format
	bool	ddmm=charstring::isYes(environment::getValue(
					"SQLR_ODBC_DATE_DDMM"));
	bool		yyyyddmm=ddmm;
	const char	*yyyyddmmstr=environment::getValue(
					"SQLR_ODBC_DATE_YYYYDDMM");
	if (yyyyddmmstr) {
		yyyyddmm=charstring::isYes(yyyyddmmstr);
	}

	// parse
	datetime::parse(value,ddmm,yyyyddmm,"/-:",true,&year,&month,&day,
				&hour,&minute,&second,&usec,&isnegative);

	// copy data out
	ds->year=(year!=-1)?year:0;
	ds->month=(month!=-1)?month:1;
	ds->day=(day!=-1)?day:1;

	debugPrintf("    value: %s\n",value);
	debugPrintf("    year: %d\n",ds->year);
	debugPrintf("    month: %d\n",ds->month);
	debugPrintf("    day: %d\n",ds->day);
}

static void SQLR_ParseTime(TIME_STRUCT *ts, const char *value) {

	// result variables
	int16_t	year=-1;
	int16_t	month=-1;
	int16_t	day=-1;
	int16_t	hour=-1;
	int16_t	minute=-1;
	int16_t	second=-1;
	int32_t	usec=-1;
	bool	isnegative=false;

	// get day/month format
	bool	ddmm=charstring::isYes(environment::getValue(
					"SQLR_ODBC_DATE_DDMM"));
	bool		yyyyddmm=ddmm;
	const char	*yyyyddmmstr=environment::getValue(
					"SQLR_ODBC_DATE_YYYYDDMM");
	if (yyyyddmmstr) {
		yyyyddmm=charstring::isYes(yyyyddmmstr);
	}

	// parse
	datetime::parse(value,ddmm,yyyyddmm,"/-:",&year,&month,&day,
				&hour,&minute,&second,&usec,&isnegative);

	// copy data out
	ts->hour=(hour!=-1)?hour:0;
	ts->minute=(minute!=-1)?minute:0;
	ts->second=(second!=-1)?second:0;

	debugPrintf("    value: %s\n",value);
	debugPrintf("    hour: %d\n",ts->hour);
	debugPrintf("    minute: %d\n",ts->minute);
	debugPrintf("    second: %d\n",ts->second);
}

static void SQLR_ParseTimeStamp(TIMESTAMP_STRUCT *tss, const char *value) {

	// result variables
	int16_t	year=-1;
	int16_t	month=-1;
	int16_t	day=-1;
	int16_t	hour=-1;
	int16_t	minute=-1;
	int16_t	second=-1;
	int32_t	usec=-1;
	bool	isnegative=false;

	// get day/month format
	bool	ddmm=charstring::isYes(environment::getValue(
					"SQLR_ODBC_DATE_DDMM"));
	bool		yyyyddmm=ddmm;
	const char	*yyyyddmmstr=environment::getValue(
					"SQLR_ODBC_DATE_YYYYDDMM");
	if (yyyyddmmstr) {
		yyyyddmm=charstring::isYes(yyyyddmmstr);
	}

	// parse
	datetime::parse(value,ddmm,yyyyddmm,"/-:",&year,&month,&day,
				&hour,&minute,&second,&usec,&isnegative);

	// copy data out
	tss->year=(year!=-1)?year:0;
	tss->month=(month!=-1)?month:1;
	tss->day=(day!=-1)?day:1;
	tss->hour=(hour!=-1)?hour:0;
	tss->minute=(minute!=-1)?minute:0;
	tss->second=(second!=-1)?second:0;
	tss->fraction=(usec!=-1)?usec*1000:0;

	debugPrintf("    value: %s\n",value);
	debugPrintf("    year: %d\n",tss->year);
	debugPrintf("    month: %d\n",tss->month);
	debugPrintf("    day: %d\n",tss->day);
	debugPrintf("    hour: %d\n",tss->hour);
	debugPrintf("    minute: %d\n",tss->minute);
	debugPrintf("    second: %d\n",tss->second);
	debugPrintf("    fraction: %d\n",tss->fraction);
}

static SQLRETURN SQLR_SQLGetData(SQLHSTMT statementhandle,
					SQLUSMALLINT columnnumber,
					SQLSMALLINT targettype,
					SQLPOINTER targetvalue,
					SQLLEN bufferlength,
					SQLLEN *strlen_or_ind) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// bail if we've already fetched beyond the end
	if (stmt->nodata) {
		debugPrintf("  after the end of the result set\n");
		SQLR_STMTSetError(stmt,NULL,0,"24000");
		return SQL_ERROR;
	}

	// bail if bufferlength < 0
	if (bufferlength<0) {
		debugPrintf("  bufferlength < 0 (%lld)\n",
						(int64_t)bufferlength);
		SQLR_STMTSetError(stmt,
			"Invalid string or buffer length",0,"HY090");
		return SQL_ERROR;
	}

	debugPrintf("  row   : %lld\n",stmt->currentgetdatarow);
	debugPrintf("  column: %d\n",(int)columnnumber);
	debugPrintf("  bufferlength: %lld\n",(int64_t)bufferlength);

	// make sure we're attempting to get a valid column
	uint32_t	colcount=stmt->cur->colCount();
	if (columnnumber<1 || columnnumber>colcount) {
		debugPrintf("  invalid column: %d\n",columnnumber);
		SQLR_STMTSetError(stmt,"Invalid descriptor index",0,"07009");
		return SQL_ERROR;
	}

	// get a zero-based version of the columnnumber
	uint32_t	col=columnnumber-1;

	// get the field
	const char	*field=stmt->cur->getField(
					stmt->currentgetdatarow,col);
	uint32_t	fieldlength=stmt->cur->getFieldLength(
					stmt->currentgetdatarow,col);
	debugPrintf("  field: %.*s%s",
			(int)((fieldlength<=80)?fieldlength:80),
			field,(fieldlength>80)?"...\n":"\n");
	debugPrintf("  fieldlength: %d\n",fieldlength);

	// get the offset
	uint64_t	*offset=&(stmt->coloffsets[
					(stmt->currentgetdatarow-
					stmt->cur->firstRowIndex())*
					stmt->cur->colCount()+col]);
	debugPrintf("  offset: %lld\n",*offset);

	// handle NULL fields
	if (!field) {
		// the NULL is fully returned on the first call; a repeat
		// call for the same field returns SQL_NO_DATA
		if (*offset) {
			debugPrintf("  null field already fetched\n");
			return SQL_NO_DATA;
		}
		*offset=1;
		if (strlen_or_ind) {
			*strlen_or_ind=SQL_NULL_DATA;
		}
		debugPrintf("  null field\n");
		return SQL_SUCCESS;
	}

	// reset targettype based on column type
	if (targettype==SQL_C_DEFAULT) {
		targettype=SQLR_MapCColumnType(stmt->conn,
						stmt->cur,col,bufferlength);
		debugPrintf("  targettype SQL_C_DEFAULT, "
						"mapped to: %d (from %s)\n",
						(int)targettype,
						stmt->cur->getColumnType(col));
	}

	// Fixed-length types can only be fetched once.  A second
	// SQLGetData() call for the same field must return SQL_NO_DATA.
	bool	fixedlength=(targettype!=SQL_C_CHAR
				#ifdef SQL_C_WCHAR
				&& targettype!=SQL_C_WCHAR
				#endif
				&& targettype!=SQL_C_BINARY);
	if (fixedlength && *offset) {
		debugPrintf("  fixed-length field already fetched\n");
		return SQL_NO_DATA;
	}

	// initialize strlen indicator
	if (strlen_or_ind) {
		*strlen_or_ind=SQLR_GetCColumnTypeSize(targettype);
		debugPrintf("  strlen_or_ind (from type): %lld\n",
						(int64_t)*strlen_or_ind);
	} else {
		debugPrintf("  NULL strlen_or_ind (not setting from type)\n");
	}

	// get the field data
	bool		trunc=false;
	bool		nodata=false;
	SQLRETURN	numericresult=SQL_SUCCESS;
	switch (targettype) {
		case SQL_C_CHAR:
		#ifdef SQL_C_WCHAR
		case SQL_C_WCHAR:
		#endif
			{
			debugPrintf("  targettype: SQL_C_(W)CHAR\n");

			uint32_t	bytestocopy;
			if (*offset<fieldlength) {

				// reset field and fieldlength re. offset
				field+=*offset;
				fieldlength-=*offset;

				// calculate size to copy
				// make sure to include the null-terminator
				if ((uint32_t)bufferlength<fieldlength+1) {
					bytestocopy=(bufferlength)?
							(bufferlength-1):0;
					*offset+=bytestocopy;
					trunc=true;
				} else {
					bytestocopy=fieldlength+1;
					*offset+=fieldlength;
				}
			} else if (!*offset) {
				// Per the ODBC spec, the first call on a
				// zero-length (but non-NULL) field should
				// return SQL_SUCCESS with the indicator set
				// to 0.  A subsequent call should return
				// SQL_NO_DATA.
				*offset=1;
				bytestocopy=0;
			} else {
				nodata=true;
				fieldlength=0;
				bytestocopy=0;
			}
			debugPrintf("  bytestocopy: %ld\n",bytestocopy);

			if (strlen_or_ind) {
				*strlen_or_ind=fieldlength;
			}

			if (targetvalue) {
				charstring::copy((char *)targetvalue,
							(const char *)field,
							bytestocopy);

				// make sure to null-terminate
				// (even if data has to be truncated)
				if (trunc && bytestocopy) {
					((char *)targetvalue)
						[bytestocopy]='\0';
				}

				debugPrintf("  value: %.*s%s",
					(int)((bytestocopy<=80)?bytestocopy:80),
					(char *)targetvalue,
					(bytestocopy>80)?"...\n":"\n");
			}
			}
			break;
		case SQL_C_SSHORT:
		case SQL_C_SHORT:
			debugPrintf("  targettype: SQL_C_(S)SHORT\n");
			if (targetvalue) {
				*((SQLSMALLINT *)targetvalue)=
					(SQLSMALLINT)
					charstring::convertToInteger(field);
				debugPrintf("  value: %d\n",
						*((SQLSMALLINT *)targetvalue));
			}
			break;
		case SQL_C_USHORT:
			debugPrintf("  targettype: SQL_C_USHORT\n");
			if (targetvalue) {
				*((SQLUSMALLINT *)targetvalue)=
					(SQLUSMALLINT)
					charstring::convertToInteger(field);
				debugPrintf("  value: %d\n",
						*((SQLUSMALLINT *)targetvalue));
			}
			break;
		case SQL_C_SLONG:
		case SQL_C_LONG:
			debugPrintf("  targettype: SQL_C_(S)LONG\n");
			if (targetvalue) {
				*((SQLINTEGER *)targetvalue)=
					(SQLINTEGER)
					charstring::convertToInteger(field);
				debugPrintf("  value: %ld\n",
						*((SQLINTEGER *)targetvalue));
			}
			break;
		//case SQL_C_BOOKMARK:
		//	(dup of SQL_C_ULONG)
		case SQL_C_ULONG:
			debugPrintf("  targettype: SQL_C_ULONG\n");
			if (targetvalue) {
				*((SQLUINTEGER *)targetvalue)=
					(SQLUINTEGER)
					charstring::convertToInteger(field);
				debugPrintf("  value: %ld\n",
						*((SQLUINTEGER *)targetvalue));
			}
			break;
		case SQL_C_FLOAT:
			debugPrintf("  targettype: SQL_C_FLOAT\n");
			if (targetvalue) {
				*((SQLREAL *)targetvalue)=
					(SQLREAL)
					charstring::convertToFloatC(field);
				debugPrintf("  value: %f\n",
						*((SQLREAL *)targetvalue));
			}
			break;
		case SQL_C_DOUBLE:
			debugPrintf("  targettype: SQL_C_DOUBLE\n");
			if (targetvalue) {
				*((SQLDOUBLE *)targetvalue)=
					(SQLDOUBLE)
					charstring::convertToFloatC(field);
				debugPrintf("  value: %f\n",
						*((SQLDOUBLE *)targetvalue));
			}
			break;
		case SQL_C_BIT:
			debugPrintf("  targettype: SQL_C_BIT\n");
			if (targetvalue) {
				((byte_t *)targetvalue)[0]=
				(charstring::contains("YyTt",field) ||
				charstring::convertToInteger(field))?'1':'0';
				debugPrintf("  value: %c\n",
					*((byte_t *)targetvalue));
			}
			break;
		case SQL_C_STINYINT:
		case SQL_C_TINYINT:
			debugPrintf("  targettype: SQL_C_(S)TINYINT\n");
			if (targetvalue) {
				*((SQLSCHAR *)targetvalue)=
					charstring::convertToInteger(field);
				debugPrintf("  value: %d\n",
						*((SQLSCHAR *)targetvalue));
			}
			break;
		case SQL_C_UTINYINT:
			debugPrintf("  targettype: SQL_C_UTINYINT\n");
			if (targetvalue) {
				*((SQLCHAR *)targetvalue)=
					charstring::convertToInteger(field);
				debugPrintf("  value: %d\n",
					*((SQLCHAR *)targetvalue));
			}
			break;
		case SQL_C_SBIGINT:
			debugPrintf("  targettype: SQL_C_SBIGINT\n");
			if (targetvalue) {
				*((SQLBIGINT *)targetvalue)=
					charstring::convertToInteger(field);
				debugPrintf("  value: %lld\n",
						*((SQLBIGINT *)targetvalue));
			}
			break;
		case SQL_C_UBIGINT:
			debugPrintf("  targettype: SQL_C_UBIGINT\n");
			if (targetvalue) {
				*((SQLUBIGINT *)targetvalue)=
					charstring::convertToInteger(field);
				debugPrintf("  value: %lld\n",
						*((SQLUBIGINT *)targetvalue));
			}
			break;
		//case SQL_C_VARBOOKMARK:
		//	(dup of SQL_C_BINARY)
		case SQL_C_BINARY:
			{
			debugPrintf("  targettype: "
				"SQL_C_BINARY/SQL_C_VARBOOKMARK\n");

			uint32_t	bytestocopy;
			if (*offset<fieldlength) {

				// reset field and fieldlength re. offset
				field+=*offset;
				fieldlength-=*offset;

				// calculate size to copy
				if ((uint32_t)bufferlength<fieldlength) {
					bytestocopy=bufferlength;
					*offset+=bytestocopy;
					trunc=true;
				} else {
					bytestocopy=fieldlength;
					*offset+=fieldlength;
				}
			} else if (!*offset) {
				// Per the ODBC spec, the first call on a
				// zero-length (but non-NULL) field should
				// return SQL_SUCCESS with the indicator set
				// to 0.  A subsequent call should return
				// SQL_NO_DATA.
				*offset=1;
				bytestocopy=0;
			} else {
				nodata=true;
				fieldlength=0;
				bytestocopy=0;
			}
			debugPrintf("  bytestocopy: %ld\n",bytestocopy);

			if (strlen_or_ind) {
				*strlen_or_ind=fieldlength;
			}

			if (targetvalue) {
				bytestring::copy((void *)targetvalue,
							(const void *)field,
							bytestocopy);
				debugPrintf("  value: ");
				debugSafePrint((char *)targetvalue,
					(bytestocopy<=80)?bytestocopy:80);
				if (bytestocopy>80) {
					debugPrintf("...");
				}
				debugPrintf("\n");
			}
			}
			break;
		case SQL_C_DATE:
		case SQL_C_TYPE_DATE:
			debugPrintf("  targettype: "
					"SQL_C_DATE/SQL_C_TYPE_DATE\n");
			if (targetvalue) {
				SQLR_ParseDate(
					(DATE_STRUCT *)targetvalue,field);
			}
			break;
		case SQL_C_TIME:
		case SQL_C_TYPE_TIME:
			debugPrintf("  targettype: "
					"SQL_C_TIME/SQL_C_TYPE_TIME\n");
			if (targetvalue) {
				SQLR_ParseTime(
					(TIME_STRUCT *)targetvalue,field);
			}
			break;
		case SQL_C_TIMESTAMP:
		case SQL_C_TYPE_TIMESTAMP:
			debugPrintf("  targettype: "
				"SQL_C_TIMESTAMP/SQL_C_TYPE_TIMESTAMP\n");
			if (targetvalue) {
				SQLR_ParseTimeStamp(
					(TIMESTAMP_STRUCT *)targetvalue,field);
			}
			break;
		case SQL_C_NUMERIC:
			debugPrintf("  targettype: SQL_C_NUMERIC\n");
			if (targetvalue) {
				numericresult=SQLR_ParseNumeric(stmt,
					(SQL_NUMERIC_STRUCT *)targetvalue,
					field,fieldlength);
				if (numericresult==SQL_ERROR) {
					debugPrintf("  returning SQL_ERROR\n");
					return SQL_ERROR;
				}
			}
			break;
		case SQL_C_GUID:
			debugPrintf("  targettype: SQL_C_GUID\n");
			if (targetvalue) {
				SQLR_ParseGuid((SQLGUID *)targetvalue,
							field,fieldlength);
			}
			break;
		case SQL_C_INTERVAL_YEAR:
		case SQL_C_INTERVAL_MONTH:
		case SQL_C_INTERVAL_DAY:
		case SQL_C_INTERVAL_HOUR:
		case SQL_C_INTERVAL_MINUTE:
		case SQL_C_INTERVAL_SECOND:
		case SQL_C_INTERVAL_YEAR_TO_MONTH:
		case SQL_C_INTERVAL_DAY_TO_HOUR:
		case SQL_C_INTERVAL_DAY_TO_MINUTE:
		case SQL_C_INTERVAL_DAY_TO_SECOND:
		case SQL_C_INTERVAL_HOUR_TO_MINUTE:
		case SQL_C_INTERVAL_HOUR_TO_SECOND:
		case SQL_C_INTERVAL_MINUTE_TO_SECOND:
			debugPrintf("  targettype: SQL_C_INTERVAL_XXX\n");
			if (targetvalue) {
				SQLR_ParseInterval((SQL_INTERVAL_STRUCT *)
							targetvalue,
							field,fieldlength);
			}
			break;
		default:
			debugPrintf("  invalid targettype\n");
			return SQL_ERROR;
	}

	// mark fixed-length fields as fetched, so the next call returns
	// SQL_NO_DATA
	if (fixedlength) {
		*offset=1;
	}

	debugPrintf("  offset: %lld\n",*offset);
	debugPrintf("  trunc: %d\n",trunc);

	if (!targetvalue) {
		debugPrintf("  NULL targetvalue (not copying out value)\n");
	}

	if (strlen_or_ind) {
		debugPrintf("  strlen_or_ind: %lld\n",(int64_t)*strlen_or_ind);
		if (*strlen_or_ind>bufferlength) {
			debugPrintf("  WARNING! strlen_or_ind>bufferlength\n");
		}
	} else {
		debugPrintf("  NULL strlen_or_ind (not copying out length)\n");
	}

	if (trunc) {
		debugPrintf("  returning SQL_SUCCESS_WITH_INFO\n");
		SQLR_STMTSetError(stmt,
			"String data, right truncation",0,"01004");
		return SQL_SUCCESS_WITH_INFO;
	}
	if (numericresult==SQL_SUCCESS_WITH_INFO) {
		debugPrintf("  returning SQL_SUCCESS_WITH_INFO\n");
		return SQL_SUCCESS_WITH_INFO;
	}
	if (nodata) {
		debugPrintf("  returning SQL_NO_DATA\n");
		return SQL_NO_DATA;
	}
	debugPrintf("  returning SQL_SUCCESS\n");
	return SQL_SUCCESS;
}

SQLRETURN SQL_API SQLGetData(SQLHSTMT statementhandle,
					SQLUSMALLINT columnnumber,
					SQLSMALLINT targettype,
					SQLPOINTER targetvalue,
					SQLLEN bufferlength,
					SQLLEN *strlen_or_ind) {
	debugFunction();
	return SQLR_SQLGetData(statementhandle,columnnumber,
				targettype,targetvalue,bufferlength,
				strlen_or_ind);
}

SQLRETURN SQL_API SQLGetDescField(SQLHDESC DescriptorHandle,
					SQLSMALLINT RecNumber,
					SQLSMALLINT FieldIdentifier,
					SQLPOINTER Value,
					SQLINTEGER BufferLength,
					SQLINTEGER *StringLength) {
	debugFunction();
	// not supported
	return SQL_ERROR;
}

SQLRETURN SQL_API SQLGetDescRec(SQLHDESC DescriptorHandle,
					SQLSMALLINT RecNumber,
					SQLCHAR *Name,
					SQLSMALLINT BufferLength,
					SQLSMALLINT *StringLength,
					SQLSMALLINT *Type,
					SQLSMALLINT *SubType,
					SQLLEN *Length,
					SQLSMALLINT *Precision,
					SQLSMALLINT *Scale,
					SQLSMALLINT *Nullable) {
	debugFunction();
	// not supported
	return SQL_ERROR;
}

static const char *odbc3states[]={
	"01S00","01S01","01S02","01S06","01S07","07S01","08S01",
	"21S01","21S02","25S01","25S02","25S03",
	"42S01","42S02","42S11","42S12","42S21","42S22",
	"HY095","HY097","HY098","HY099","HY100","HY101","HY105",
	"HY107","HY109","HY110","HY111","HYT00","HYT01",
	"IM001","IM002","IM003","IM004","IM005","IM006","IM007",
	"IM008","IM010","IM011","IM012",NULL
};

static const char *diagFieldSqlState(const char *sqlstate,
					const char *error) {
	if (!charstring::isNullOrEmpty(sqlstate)) {
		return sqlstate;
	}
	return (charstring::isNullOrEmpty(error))?"00000":"HY000";
}

// copies diagnostic record "recnumber" of the statement into "rec",
// returns false if there is no such record
static bool SQLR_STMTGetDiagRecord(STMT *stmt,
					SQLSMALLINT recnumber,
					diagrecord *rec) {

	// a fetch's or a parameter array's records
	if (stmt->diagrecordcount) {
		if (recnumber>stmt->diagrecordcount) {
			return false;
		}
		*rec=stmt->diagrecords[(recnumber>1)?recnumber-1:0];
		return true;
	}

	// the single record
	if (recnumber>1) {
		return false;
	}
	rec->error=stmt->error;
	rec->errn=stmt->errn;
	charstring::copy(rec->sqlstate,stmt->sqlstate);
	rec->rownumber=SQL_NO_ROW_NUMBER;
	rec->columnnumber=SQL_NO_COLUMN_NUMBER;
	return true;
}

SQLRETURN SQL_API SQLGetDiagField(SQLSMALLINT handletype,
					SQLHANDLE handle,
					SQLSMALLINT recnumber,
					SQLSMALLINT diagidentifier,
					SQLPOINTER diaginfo,
					SQLSMALLINT bufferlength,
					SQLSMALLINT *stringlength) {
	debugFunction();

	debugPrintf("  recnumber: %d\n",(int)recnumber);

	// only statements have more than 1 error record
	if (recnumber>1 && handletype!=SQL_HANDLE_STMT) {
		return SQL_NO_DATA;
	}

	union {
		const char	*strval;
		SQLLEN		lenval;
		SQLINTEGER	intval;
	} val;
	int16_t	type=-1;
	diagrecord	rec;

	switch (handletype) {
		case SQL_HANDLE_ENV:
			{
			debugPrintf("  handletype: SQL_HANDLE_ENV\n");
			ENV	*env=(ENV *)handle;
			if (handle==SQL_NULL_HENV || !env) {
				debugPrintf("  NULL env handle\n");
				return SQL_INVALID_HANDLE;
			}

			// get the requested data
			if (diagidentifier!=SQL_DIAG_SQLSTATE) {
				// anything else is not supported
				debugPrintf("  diagidentifier: %d "
						"(unsupported)\n",
						diagidentifier);
				return SQL_NO_DATA;
			}
			val.strval=diagFieldSqlState(env->sqlstate,
							env->error);
			debugPrintf("  diagidentifier: "
					"SQL_DIAG_SQLSTATE: %s\n",
					val.strval);
			type=0;
			}
			break;
		case SQL_HANDLE_DBC:
			{
			debugPrintf("  handletype: SQL_HANDLE_DBC\n");

			// invalid handle...
			CONN	*conn=(CONN *)handle;
			if (handle==SQL_NULL_HSTMT || !conn) {
				debugPrintf("  NULL conn handle\n");
				return SQL_INVALID_HANDLE;
			}

			// get the requested data
			switch (diagidentifier) {
				case SQL_DIAG_CLASS_ORIGIN:
					debugPrintf("  diagidentifier: "
						"SQL_DIAG_CLASS_ORIGIN\n");
					debugPrintf("  sqlstate: %s\n",
							conn->sqlstate);
					if (!charstring::compare(
						conn->sqlstate,"IM",2)) {
						val.strval="ODBC 3.0";
					} else {
						val.strval="ISO 9075";
					}
					type=0;
					break;
				case SQL_DIAG_SUBCLASS_ORIGIN:
					debugPrintf("  diagidentifier: "
						"SQL_DIAG_SUBCLASS_ORIGIN\n");
					debugPrintf("  sqlstate: %s\n",
							conn->sqlstate);
					if (charstring::isInSet(
							conn->sqlstate,
							odbc3states)) {
						val.strval="ODBC 3.0";
					} else {
						val.strval="ISO 9075";
					}
					type=0;
					break;
				case SQL_DIAG_CONNECTION_NAME:
					debugPrintf("  diagidentifier: "
						"SQL_DIAG_CONNECTION_NAME\n");
					// return the server name for this too
					val.strval=conn->server;
					type=0;
					break;
				case SQL_DIAG_SERVER_NAME:
					debugPrintf("  diagidentifier: "
						"SQL_DIAG_SERVER_NAME\n");
					val.strval=conn->server;
					type=0;
					break;
				case SQL_DIAG_SQLSTATE:
					val.strval=diagFieldSqlState(
							conn->sqlstate,
							conn->error);
					debugPrintf("  diagidentifier: "
						"SQL_DIAG_SQLSTATE: %s\n",
						val.strval);
					type=0;
					break;
				default:
					// anything else is not supported
					debugPrintf("  diagidentifier: %d "
							"(unsupported)\n",
							diagidentifier);
					return SQL_NO_DATA;
			}
			}
			break;
		case SQL_HANDLE_STMT:
			{
			debugPrintf("  handletype: SQL_HANDLE_STMT\n");
			STMT	*stmt=(STMT *)handle;
			if (handle==SQL_NULL_HSTMT || !stmt) {
				debugPrintf("  NULL stmt handle\n");
				return SQL_INVALID_HANDLE;
			}
			switch (diagidentifier) {
				case SQL_DIAG_ROW_COUNT:
					debugPrintf("  diagidentifier: "
						"SQL_DIAG_ROW_COUNT: %lld\n",
						stmt->cur->affectedRows());
					val.lenval=stmt->cur->affectedRows();
					type=1;
					break;
				case SQL_DIAG_NUMBER:
					// the single record counts only if it
					// holds an error or a warning
					val.intval=stmt->diagrecordcount;
					if (!val.intval) {
						val.intval=(charstring::compare(
							diagFieldSqlState(
								stmt->sqlstate,
								stmt->error),
							"00000"))?1:0;
					}
					debugPrintf("  diagidentifier: "
						"SQL_DIAG_NUMBER: %d\n",
						(int)val.intval);
					type=2;
					break;
				case SQL_DIAG_SQLSTATE:
					if (!SQLR_STMTGetDiagRecord(stmt,
							recnumber,&rec)) {
						return SQL_NO_DATA;
					}
					val.strval=diagFieldSqlState(
							rec.sqlstate,
							rec.error);
					debugPrintf("  diagidentifier: "
						"SQL_DIAG_SQLSTATE: %s\n",
						val.strval);
					type=0;
					break;
				case SQL_DIAG_ROW_NUMBER:
					if (!SQLR_STMTGetDiagRecord(stmt,
							recnumber,&rec)) {
						return SQL_NO_DATA;
					}
					val.lenval=rec.rownumber;
					debugPrintf("  diagidentifier: "
						"SQL_DIAG_ROW_NUMBER: %lld\n",
						(int64_t)val.lenval);
					type=1;
					break;
				case SQL_DIAG_COLUMN_NUMBER:
					if (!SQLR_STMTGetDiagRecord(stmt,
							recnumber,&rec)) {
						return SQL_NO_DATA;
					}
					val.intval=rec.columnnumber;
					debugPrintf("  diagidentifier: "
						"SQL_DIAG_COLUMN_NUMBER: %d\n",
						(int)val.intval);
					type=2;
					break;
				case SQL_DIAG_CURSOR_ROW_COUNT:
					val.lenval=
						stmt->cur->rowCount()-
						stmt->cur->firstRowIndex();
					debugPrintf("  diagidentifier: "
						"SQL_CURSOR_DIAG_ROW_COUNT: "
							"%lld\n",val.lenval);
					type=1;
					break;
				default:
					// anything else is not supported
					debugPrintf("  diagidentifier: %d "
							"(unsupported)\n",
							diagidentifier);
					return SQL_NO_DATA;
			}
			}
			break;
		case SQL_HANDLE_DESC:
			debugPrintf("  handletype: SQL_HANDLE_DESC\n");
			debugPrintf("  diagidentifier: %d (unsupported)\n",
								diagidentifier);
			// not supported
			return SQL_NO_DATA;
		default:
			debugPrintf("  invalid handletype\n");
			return SQL_ERROR;
	}


	debugPrintf("  bufferlength: %d\n",(int)bufferlength);

	// copy out the value and length
	SQLSMALLINT	valuelength=0;
	switch (type) {
		case -1:
			debugPrintf("  (not copying out any value)\n");
			break;
		case 0:
			debugPrintf("  strval: %s\n",val.strval);
			valuelength=charstring::getLength(val.strval);
			if (diaginfo && bufferlength) {

				charstring::safeCopy((char *)diaginfo,
							bufferlength,
							val.strval);

				// make sure to null-terminate
				// (even if data has to be truncated)
				((char *)diaginfo)[bufferlength-1]='\0';

				if (valuelength>bufferlength) {
					debugPrintf("  WARNING! valuelength>"
							"bufferlength\n");
				}
			} else {
				if (!diaginfo) {
					debugPrintf("  NULL diaginfo or "
						"(not copying out strval)\n");
				}
				if (!bufferlength) {
					debugPrintf("  0 bufferlength "
						"(not copying out strval)\n");
				}
			}
			break;
		case 1:
			debugPrintf("  lenval: %d\n",val.lenval);
			valuelength=sizeof(SQLLEN);
			if (diaginfo) {
				*((SQLLEN *)diaginfo)=val.lenval;
			} else {
				debugPrintf("  NULL diaginfo "
						"(not copying out lenval)\n");
			}
			break;
		case 2:
			debugPrintf("  intval: %d\n",(int)val.intval);
			valuelength=sizeof(SQLINTEGER);
			if (diaginfo) {
				*((SQLINTEGER *)diaginfo)=val.intval;
			} else {
				debugPrintf("  NULL diaginfo "
						"(not copying out intval)\n");
			}
			break;
	}
	debugPrintf("  valuelength: %d\n",(int)valuelength);
	if (stringlength) {
		*stringlength=valuelength;
	} else {
		debugPrintf("  NULL stringlength "
					"(not copying out valuelength)\n");
	}

	return SQL_SUCCESS;
}

static SQLRETURN SQLR_SQLGetDiagRec(SQLSMALLINT handletype,
					SQLHANDLE handle,
					SQLSMALLINT recnumber,
					SQLCHAR *sqlstate,
					SQLINTEGER *nativeerror,
					SQLCHAR *messagetext,
					SQLSMALLINT bufferlength,
					SQLSMALLINT *textlength) {
	debugFunction();

	debugPrintf("  recnumber: %d\n",(int)recnumber);

	// only statements have more than 1 error record
	if (recnumber>1 && handletype!=SQL_HANDLE_STMT) {
		return SQL_NO_DATA;
	}

	// initialize error and sqlstate
	const char	*error=NULL;
	const char	*sqlst=NULL;
	SQLINTEGER	errn=0;
	diagrecord	rec;

	switch (handletype) {
		case SQL_HANDLE_ENV:
			{
			debugPrintf("  handletype: SQL_HANDLE_ENV\n");
			ENV	*env=(ENV *)handle;
			if (handle==SQL_NULL_HSTMT || !env) {
				debugPrintf("  NULL env handle\n");
				return SQL_INVALID_HANDLE;
			}
			error=env->error;
			errn=env->errn;
			sqlst=env->sqlstate;
			}
			break;
		case SQL_HANDLE_DBC:
			{
			debugPrintf("  handletype: SQL_HANDLE_DBC\n");
			CONN	*conn=(CONN *)handle;
			if (handle==SQL_NULL_HSTMT || !conn) {
				debugPrintf("  NULL conn handle\n");
				return SQL_INVALID_HANDLE;
			}
			error=conn->error;
			errn=conn->errn;
			sqlst=conn->sqlstate;
			}
			break;
		case SQL_HANDLE_STMT:
			{
			debugPrintf("  handletype: SQL_HANDLE_STMT\n");
			STMT	*stmt=(STMT *)handle;
			if (handle==SQL_NULL_HSTMT || !stmt) {
				debugPrintf("  NULL stmt handle\n");
				return SQL_INVALID_HANDLE;
			}
			if (!SQLR_STMTGetDiagRecord(stmt,recnumber,&rec)) {
				return SQL_NO_DATA;
			}
			error=rec.error;
			errn=rec.errn;
			sqlst=rec.sqlstate;
			}
			break;
		case SQL_HANDLE_DESC:
			debugPrintf("  handletype: SQL_HANDLE_DESC\n");
			// descriptors don't track diagnostic records
			return SQL_NO_DATA;
		default:
			debugPrintf("  invalid handletype\n");
			return SQL_ERROR;
	}

	// finagle sqlst
	if (charstring::isNullOrEmpty(sqlst)) {
		if (!charstring::isNullOrEmpty(error)) {
			// General error
			sqlst="HY000";
		} else {
			// success
			sqlst="00000";
		}
	}

	// copy out the data
	if (nativeerror) {
		*nativeerror=errn;
		debugPrintf("  nativeerror: %lld\n",(int64_t)*nativeerror);
	} else {
		debugPrintf("  NULL nativerror "
				"(not copying out: %lld)\n",(int64_t)errn);
	}
	if (sqlstate) {
		charstring::copy((char *)sqlstate,sqlst);
		debugPrintf("  sqlstate: %s\n",
				((char *)sqlstate)?(char *)sqlstate:"");
	} else {
		debugPrintf("  NULL sqlstate "
				"(not copying out: %s)\n",(sqlst)?sqlst:"");
	}

	SQLSMALLINT	valuelength=charstring::getLength(error);
	if (messagetext && bufferlength) {

		charstring::safeCopy((char *)messagetext,
					(size_t)bufferlength,
					error);
		valuelength=charstring::getLength((const char *)messagetext);

		// make sure to null-terminate
		// (even if data has to be truncated)
		((char *)messagetext)[bufferlength-1]='\0';

		if (valuelength>bufferlength) {
			debugPrintf("  WARNING! valuelength>textlength\n");
		}

		debugPrintf("  messagetext: %s\n",messagetext);
	} else {
		debugPrintf("  NULL value or 0 bufferlength "
					"(not copying out: %s)\n",error);
	}
	if (textlength) {
		*textlength=valuelength;
		debugPrintf("  textlength: %d\n",(int)*textlength);
	} else {
		debugPrintf("  NULL textlength (not copying out: %d\n",
								valuelength);
	}

	return SQL_SUCCESS;
}

SQLRETURN SQL_API SQLGetDiagRec(SQLSMALLINT handletype,
					SQLHANDLE handle,
					SQLSMALLINT recnumber,
					SQLCHAR *sqlstate,
					SQLINTEGER *nativeerror,
					SQLCHAR *messagetext,
					SQLSMALLINT bufferlength,
					SQLSMALLINT *textlength) {
	debugFunction();
	return SQLR_SQLGetDiagRec(handletype,handle,recnumber,sqlstate,
					nativeerror,messagetext,bufferlength,
					textlength);
}

SQLRETURN SQL_API SQLGetEnvAttr(SQLHENV environmenthandle,
					SQLINTEGER attribute,
					SQLPOINTER value,
					SQLINTEGER bufferlength,
					SQLINTEGER *stringlength) {
	debugFunction();

	ENV	*env=(ENV *)environmenthandle;
	if (environmenthandle==SQL_NULL_HENV || !env) {
		debugPrintf("  NULL env handle\n");
		return SQL_INVALID_HANDLE;
	}

	union {
		const char	*strval;
		SQLUINTEGER	uintval;
		SQLPOINTER	ptrval;
	} val;
	int16_t	type=-1;

	switch (attribute) {
		case SQL_ATTR_OUTPUT_NTS:
			debugPrintf("  attribute: "
					"SQL_ATTR_OUTPUT_NTS\n");
			// this one is hardcoded to true
			// and can't be set to false
			val.uintval=SQL_TRUE;
			type=1;
			break;
		case SQL_ATTR_ODBC_VERSION:
			debugPrintf("  attribute: "
					"SQL_ATTR_ODBC_VERSION\n");
			val.uintval=env->odbcversion;
			type=1;
			debugPrintf("    odbcversion: %d\n",
						(int)env->odbcversion);
			break;
		case SQL_ATTR_CONNECTION_POOLING:
			debugPrintf("  attribute: "
					"SQL_ATTR_CONNECTION_POOLING\n");
			// this one is hardcoded to "off"
			// and can't be changed
			val.uintval=SQL_CP_OFF;
			type=1;
			break;
		case SQL_ATTR_CP_MATCH:
			debugPrintf("  attribute: "
					"SQL_ATTR_CP_MATCH\n");
			// this one is hardcoded to "default"
			// and can't be changed
			val.uintval=SQL_CP_MATCH_DEFAULT;
			type=1;
			break;
		case 1061:
			// Progress SQL_ATTR_APP_WCHAR_TYPE
			debugPrintf("  attribute: "
					"SQL_ATTR_APP_WCHAR_TYPE\n");
			// options include:
			// SQL_DD_CP_UTF16 - 3
			// SQL_DD_CP_UTF8  - 2
			// SQL_DD_CP_UCS2  - 1
			// SQL_DD_CP_ANSI  - 0
			// progress reads these back as a SQLPOINTER
			val.ptrval=(SQLPOINTER)(SQLULEN)2;
			type=2;
			break;
		case 1062:
			// Progress SQL_ATTR_APP_UNICODE_TYPE
			debugPrintf("  attribute: "
					"SQL_ATTR_APP_UNICODE_TYPE\n");
			// options include:
			// SQL_DD_CP_UTF16 - 3
			// SQL_DD_CP_UTF8  - 2
			// SQL_DD_CP_UCS2  - 1
			// SQL_DD_CP_ANSI  - 0
			// progress reads these back as a SQLPOINTER
			val.ptrval=(SQLPOINTER)(SQLULEN)2;
			type=2;
			break;
		case 1065:
			// Progress SQL_ATTR_DRIVER_UNICODE_TYPE
			debugPrintf("  attribute: "
					"SQL_ATTR_DRIVER_UNICODE_TYPE\n");
			// options include:
			// SQL_DD_CP_UTF16 - 3
			// SQL_DD_CP_UTF8  - 2
			// SQL_DD_CP_UCS2  - 1
			// SQL_DD_CP_ANSI  - 0
			// progress reads these back as a SQLPOINTER
			val.ptrval=(SQLPOINTER)(SQLULEN)2;
			type=2;
			break;
		default:
			debugPrintf("  invalid attribute: %d\n",attribute);
			SQLR_ENVSetError(env,
				"Optional feature not implemented",0,"HYC00");
			return SQL_ERROR;
			break;
	}


	// copy out the value and length
	SQLSMALLINT	valuelength=0;
	switch (type) {
		case -1:
			debugPrintf("  (not copying out any value)\n");
			break;
		case 0:
			debugPrintf("  strval: %s\n",val.strval);
			valuelength=charstring::getLength(val.strval);
			debugPrintf("  bufferlength: %d\n",(int)bufferlength);
			if (value && bufferlength) {

				charstring::safeCopy((char *)value,
							bufferlength,
							val.strval);

				// make sure to null-terminate
				// (even if data has to be truncated)
				((char *)value)[bufferlength-1]='\0';

				if (valuelength>bufferlength) {
					debugPrintf("  WARNING! valuelength>"
							"bufferlength\n");
				}
			} else {
				if (!value) {
					debugPrintf("  NULL value "
						"(not copying out strval)\n");
				}
				if (!bufferlength) {
					debugPrintf("  0 bufferlength "
						"(not copying out strval)\n");
				}
			}
			break;
		case 1:
			debugPrintf("  uintval: %d\n",val.uintval);
			valuelength=sizeof(SQLUINTEGER);
			if (value) {
				*((SQLUINTEGER *)value)=val.uintval;
			} else {
				debugPrintf("  NULL value "
						"(not copying out uintval)\n");
			}
			break;
		case 2:
			debugPrintf("  ptrval: %p\n",val.ptrval);
			valuelength=sizeof(SQLPOINTER);
			if (value) {
				*((SQLPOINTER *)value)=val.ptrval;
			} else {
				debugPrintf("  NULL value "
						"(not copying out ptrval)\n");
			}
			break;
	}
	debugPrintf("  valuelength: %d\n",(int)valuelength);
	if (stringlength) {
		*stringlength=valuelength;
	} else {
		debugPrintf("  NULL stringlength "
					"(not copying out valuelength)\n");
	}

	return SQL_SUCCESS;
}

static SQLRETURN SQLR_SQLGetFunctions(SQLHDBC connectionhandle,
					SQLUSMALLINT functionid,
					SQLUSMALLINT *supported) {
	debugFunction();

	CONN	*conn=(CONN *)connectionhandle;
	if (connectionhandle==SQL_NULL_HANDLE || !conn || !conn->con) {
		if (!conn) {
			debugPrintf("  NULL conn handle\n");
		} else {
			debugPrintf("  NULL conn->con handle\n");
		}
		return SQL_INVALID_HANDLE;
	}

	switch (functionid) {
		case SQL_API_ALL_FUNCTIONS:
			debugPrintf("  functionid: "
				"SQL_API_ALL_FUNCTIONS "
				"- true\n");

			for (uint16_t i=0; i<100; i++) {
				if (i==SQL_API_ALL_FUNCTIONS
					#if (ODBCVER >= 0x0300)
					|| i==SQL_API_ODBC3_ALL_FUNCTIONS
					#endif
					) {
					supported[i]=SQL_TRUE;
				} else {
					SQLR_SQLGetFunctions(
							connectionhandle,
							i,&supported[i]);
				}
			}

			// clear any error that might have been set during
			// the recursive call
			SQLR_CONNClearError(conn);

			break;
		case SQL_API_SQLALLOCCONNECT:
			debugPrintf("  functionid: "
				"SQL_API_SQLALLOCCONNECT "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLALLOCENV:
			debugPrintf("  functionid: "
				"SQL_API_SQLALLOCENV "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#if (ODBCVER >= 0x0300)
		case SQL_API_SQLALLOCHANDLE:
			debugPrintf("  functionid: "
				"SQL_API_SQLALLOCHANDLE "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#endif
		case SQL_API_SQLALLOCSTMT:
			debugPrintf("  functionid: "
				"SQL_API_SQLALLOCSTMT "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLBINDCOL:
			debugPrintf("  functionid: "
				"SQL_API_SQLBINDCOL "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#if (ODBCVER >= 0x0300)
		case SQL_API_SQLBINDPARAM:
			debugPrintf("  functionid: "
				"SQL_API_SQLBINDPARAM "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLCLOSECURSOR:
			debugPrintf("  functionid: "
				"SQL_API_SQLCLOSECURSOR "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLCOLATTRIBUTE:
		//case SQL_API_SQLCOLATTRIBUTES:
			debugPrintf("  functionid: "
				"SQL_API_SQLCOLATTRIBUTE "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#endif
		case SQL_API_SQLCONNECT:
			debugPrintf("  functionid: "
				"SQL_API_SQLCONNECT "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#if (ODBCVER >= 0x0300)
		case SQL_API_SQLCOPYDESC:
			debugPrintf("  functionid: "
				"SQL_API_SQLCOPYDESC "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#endif
		case SQL_API_SQLDESCRIBECOL:
			debugPrintf("  functionid: "
				"SQL_API_SQLDESCRIBECOL "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLDISCONNECT:
			debugPrintf("  functionid: "
				"SQL_API_SQLDISCONNECT "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#if (ODBCVER >= 0x0300)
		case SQL_API_SQLENDTRAN:
			debugPrintf("  functionid: "
				"SQL_API_SQLENDTRAN "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#endif
		case SQL_API_SQLERROR:
			debugPrintf("  functionid: "
				"SQL_API_SQLERROR "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLEXECDIRECT:
			debugPrintf("  functionid: "
				"SQL_API_SQLEXECDIRECT "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLEXECUTE:
			debugPrintf("  functionid: "
				"SQL_API_SQLEXECUTE "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLFETCH:
			debugPrintf("  functionid: "
				"SQL_API_SQLFETCH "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#if (ODBCVER >= 0x0300)
		case SQL_API_SQLFETCHSCROLL:
			debugPrintf("  functionid: "
				"SQL_API_SQLFETCHSCROLL "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#endif
		case SQL_API_SQLFREECONNECT:
			debugPrintf("  functionid: "
				"SQL_API_SQLFREECONNECT "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLFREEENV:
			debugPrintf("  functionid: "
				"SQL_API_SQLFREEENV "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#if (ODBCVER >= 0x0300)
		case SQL_API_SQLFREEHANDLE:
			debugPrintf("  functionid: "
				"SQL_API_SQLFREEHANDLE "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#endif
		case SQL_API_SQLFREESTMT:
			debugPrintf("  functionid: "
				"SQL_API_SQLFREESTMT "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLGETCONNECTOPTION:
			debugPrintf("  functionid: "
				"SQL_API_SQLGETCONNECTOPTION "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLGETCURSORNAME:
			debugPrintf("  functionid: "
				"SQL_API_SQLGETCURSORNAME "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLGETDATA:
			debugPrintf("  functionid: "
				"SQL_API_SQLGETDATA "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#if (ODBCVER >= 0x0300)
		case SQL_API_SQLGETDIAGFIELD:
			debugPrintf("  functionid: "
				"SQL_API_SQLGETDIAGFIELD "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLGETDIAGREC:
			debugPrintf("  functionid: "
				"SQL_API_SQLGETDIAGREC "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLGETENVATTR:
			debugPrintf("  functionid: "
				"SQL_API_SQLGETENVATTR "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#endif
		case SQL_API_SQLGETFUNCTIONS:
			debugPrintf("  functionid: "
				"SQL_API_SQLGETFUNCTIONS "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLGETINFO:
			debugPrintf("  functionid: "
				"SQL_API_SQLGETINFO "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#if (ODBCVER >= 0x0300)
		case SQL_API_SQLGETSTMTATTR:
			debugPrintf("  functionid: "
				"SQL_API_SQLGETSTMTATTR "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#endif
		case SQL_API_SQLGETSTMTOPTION:
			debugPrintf("  functionid: "
				"SQL_API_SQLGETSTMTOPTION "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLGETTYPEINFO:
			debugPrintf("  functionid: "
				"SQL_API_SQLGETTYPEINFO "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLNUMRESULTCOLS:
			debugPrintf("  functionid: "
				"SQL_API_SQLNUMRESULTCOLS "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLPREPARE:
			debugPrintf("  functionid: "
				"SQL_API_SQLPREPARE "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLROWCOUNT:
			debugPrintf("  functionid: "
				"SQL_API_SQLROWCOUNT "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#if (ODBCVER >= 0x0300)
		case SQL_API_SQLSETCONNECTATTR:
			debugPrintf("  functionid: "
				"SQL_API_SQLSETCONNECTATTR "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#endif
		case SQL_API_SQLSETCONNECTOPTION:
			debugPrintf("  functionid: "
				"SQL_API_SQLSETCONNECTOPTION "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLSETCURSORNAME:
			debugPrintf("  functionid: "
				"SQL_API_SQLSETCURSORNAME "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#if (ODBCVER >= 0x0300)
		case SQL_API_SQLSETENVATTR:
			debugPrintf("  functionid: "
				"SQL_API_SQLSETENVATTR "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#endif
		case SQL_API_SQLSETPARAM:
			debugPrintf("  functionid: "
				"SQL_API_SQLSETPARAM "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#if (ODBCVER >= 0x0300)
		case SQL_API_SQLSETSTMTATTR:
			debugPrintf("  functionid: "
				"SQL_API_SQLSETSTMTATTR "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#endif
		case SQL_API_SQLSETSTMTOPTION:
			debugPrintf("  functionid: "
				"SQL_API_SQLSETSTMTOPTION "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLTRANSACT:
			debugPrintf("  functionid: "
				"SQL_API_SQLTRANSACT "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#if (ODBCVER >= 0x0300)
		case SQL_API_SQLALLOCHANDLESTD:
			debugPrintf("  functionid: "
				"SQL_API_SQLALLOCHANDLESTD "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#endif
		case SQL_API_SQLBINDPARAMETER:
			debugPrintf("  functionid: "
				"SQL_API_SQLBINDPARAMETER "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLBROWSECONNECT:
			debugPrintf("  functionid: "
				"SQL_API_SQLBROWSECONNECT "
				"- false\n");
			*supported=SQL_FALSE;
			break;
		case SQL_API_SQLDRIVERCONNECT:
			debugPrintf("  functionid: "
				"SQL_API_SQLDRIVERCONNECT "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLEXTENDEDFETCH:
			debugPrintf("  functionid: "
				"SQL_API_SQLEXTENDEDFETCH "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLMORERESULTS:
			debugPrintf("  functionid: "
				"SQL_API_SQLMORERESULTS "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLNUMPARAMS:
			debugPrintf("  functionid: "
				"SQL_API_SQLNUMPARAMS "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLPARAMOPTIONS:
			debugPrintf("  functionid: "
				"SQL_API_SQLPARAMOPTIONS "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLSETPOS:
			debugPrintf("  functionid: "
				"SQL_API_SQLSETPOS "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLSETSCROLLOPTIONS:
			debugPrintf("  functionid: "
				"SQL_API_SQLSETSCROLLOPTIONS "
				"- false\n");
			*supported=SQL_FALSE;
			break;
		case SQL_API_SQLCANCEL:
			debugPrintf("  functionid: "
				"SQL_API_SQLCANCEL "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLCOLUMNS:
			debugPrintf("  functionid: "
				"SQL_API_SQLCOLUMNS "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLDATASOURCES:
			debugPrintf("  functionid: "
				"SQL_API_SQLDATASOURCES "
				"- false\n");
			*supported=SQL_FALSE;
			break;
		case SQL_API_SQLPUTDATA:
			debugPrintf("  functionid: "
				"SQL_API_SQLPUTDATA "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLPARAMDATA:
			debugPrintf("  functionid: "
				"SQL_API_SQLPARAMDATA "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#if (ODBCVER >= 0x0300)
		case SQL_API_SQLGETCONNECTATTR:
			debugPrintf("  functionid: "
				"SQL_API_SQLGETCONNECTATTR "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#endif
		case SQL_API_SQLSPECIALCOLUMNS:
			debugPrintf("  functionid: "
				"SQL_API_SQLSPECIALCOLUMNS "
				"- false\n");
			*supported=SQL_FALSE;
			break;
		case SQL_API_SQLSTATISTICS:
			debugPrintf("  functionid: "
				"SQL_API_SQLSTATISTICS "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLTABLES:
			debugPrintf("  functionid: "
				"SQL_API_SQLTABLES "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		#if (ODBCVER >= 0x0300)
		case SQL_API_SQLBULKOPERATIONS:
			debugPrintf("  functionid: "
				"SQL_API_SQLBULKOPERATIONS "
				"- false\n");
			*supported=SQL_FALSE;
			break;
		#endif
		case SQL_API_SQLCOLUMNPRIVILEGES:
			debugPrintf("  functionid: "
				"SQL_API_SQLCOLUMNPRIVILEGES "
				"- false\n");
			*supported=SQL_FALSE;
			break;
		case SQL_API_SQLDESCRIBEPARAM:
			debugPrintf("  functionid: "
				"SQL_API_SQLDESCRIBEPARAM "
				"- false\n");
			*supported=SQL_FALSE;
			break;
		case SQL_API_SQLFOREIGNKEYS:
			debugPrintf("  functionid: "
				"SQL_API_SQLFOREIGNKEYS "
				"- false\n");
			*supported=SQL_FALSE;
			break;
		case SQL_API_SQLNATIVESQL:
			debugPrintf("  functionid: "
				"SQL_API_SQLNATIVESQL "
				"- false\n");
			*supported=SQL_FALSE;
			break;
		case SQL_API_SQLPRIMARYKEYS:
			debugPrintf("  functionid: "
				"SQL_API_SQLPRIMARYKEYS "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLPROCEDURECOLUMNS:
			debugPrintf("  functionid: "
				"SQL_API_SQLPROCEDURECOLUMNS "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLPROCEDURES:
			debugPrintf("  functionid: "
				"SQL_API_SQLPROCEDURES "
				"- true\n");
			*supported=SQL_TRUE;
			break;
		case SQL_API_SQLTABLEPRIVILEGES:
			debugPrintf("  functionid: "
				"SQL_API_SQLTABLEPRIVILEGES "
				"- false\n");
			*supported=SQL_FALSE;
			break;
		case SQL_API_SQLDRIVERS:
			debugPrintf("  functionid: "
				"SQL_API_SQLDRIVERS "
				"- true (provided by driver manager)\n");
			*supported=SQL_TRUE;
			break;
		#if (ODBCVER >= 0x0300)
		case SQL_API_SQLGETDESCFIELD:
			debugPrintf("  functionid: "
				"SQL_API_SQLGETDESCFIELD "
				"- false\n");
			*supported=SQL_FALSE;
			break;
		case SQL_API_SQLGETDESCREC:
			debugPrintf("  functionid: "
				"SQL_API_SQLGETDESCREC "
				"- false\n");
			*supported=SQL_FALSE;
			break;
		case SQL_API_SQLSETDESCFIELD:
			debugPrintf("  functionid: "
				"SQL_API_SQLSETDESCFIELD "
				"- false\n");
			*supported=SQL_FALSE;
			break;
		case SQL_API_SQLSETDESCREC:
			debugPrintf("  functionid: "
				"SQL_API_SQLSETDESCREC "
				"- false\n");
			*supported=SQL_FALSE;
			break;
		case SQL_API_ODBC3_ALL_FUNCTIONS:
			debugPrintf("  functionid: "
				"SQL_API_ODBC3_ALL_FUNCTIONS "
				"- true\n");

			// populate the bitmap...
			for (uint16_t i=0;
				i<SQL_API_ODBC3_ALL_FUNCTIONS_SIZE*16; i++) {

				// determine the bitmap element
				// and position within the element
				uint16_t	element=i/16;
				uint16_t	position=i%16;

				// init the bitmap element
				if (!position) {
					supported[element]=0;
				}

				// is this function supported?
				SQLUSMALLINT	sup=SQL_FALSE;
				if (i==SQL_API_ALL_FUNCTIONS ||
					i==SQL_API_ODBC3_ALL_FUNCTIONS) {
					sup=SQL_TRUE;
				} else {
					SQLR_SQLGetFunctions(
							connectionhandle,
							i,&sup);
				}

				// update the bitmap
				supported[element]|=sup<<position;

				// debug...
				debugPrintf("%d(%d:%d) = %d  ",
						i,element,position,sup);
				debugPrintf("(%d = ",element);
				debugPrintBits((uint16_t)supported[element]);
				debugPrintf(")\n");
			}
			// clear any error that might have been set during
			// the recursive call
			SQLR_CONNClearError(conn);
			break;
		#endif
		#if (ODBCVER >= 0x0380)
		case SQL_API_SQLCANCELHANDLE:
			debugPrintf("  functionid: "
				"SQL_API_SQLCANCELHANDLE "
				"- false\n");
			*supported=SQL_FALSE;
			break;
		#endif
		default:
			debugPrintf("  invalid functionid: %d\n",functionid);
			*supported=SQL_FALSE;
			SQLR_CONNSetError(conn,"Function type out of range",
								0,"HY095");
			return SQL_ERROR;
	}

	return SQL_SUCCESS;
}

SQLRETURN SQL_API SQLGetFunctions(SQLHDBC connectionhandle,
					SQLUSMALLINT functionid,
					SQLUSMALLINT *supported) {
	debugFunction();
	return SQLR_SQLGetFunctions(connectionhandle,functionid,supported);
}

static SQLUINTEGER SQLR_FetchDirection(CONN *conn) {

	SQLUINTEGER	retval=0;

	// get what the backend supports
	const char	*rst=
		conn->con->getDatabaseFeature("result_set_types");
	if (!rst) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(rst,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"FORWARD_ONLY")) {
			retval|=SQL_FD_FETCH_NEXT;
		} else if (!charstring::compare(f,"SCROLL_INSENSITIVE") ||
				!charstring::compare(f,"SCROLL_SENSITIVE")) {
			retval|=SQL_FD_FETCH_FIRST|
				SQL_FD_FETCH_LAST|
				SQL_FD_FETCH_PRIOR|
				SQL_FD_FETCH_ABSOLUTE|
				SQL_FD_FETCH_RELATIVE;
		}
		delete[] parts[i];
	}
	delete[] parts;

	// keep only what sqlrelay currently supports
	retval&=SQL_FD_FETCH_NEXT;

	return retval;
}

static bool SQLR_FeatureContains(CONN *conn,
				const char *feature,
				const char *target);

static SQLUSMALLINT SQLR_IdentifierCase(CONN *conn) {
	if (SQLR_FeatureContains(conn,
			"identifier_case_storage","UPPER")) {
		return SQL_IC_UPPER;
	} else if (SQLR_FeatureContains(conn,
			"identifier_case_storage","LOWER")) {
		return SQL_IC_LOWER;
	} else if (SQLR_FeatureContains(conn,
			"identifier_case_storage","SENSITIVE")) {
		return SQL_IC_SENSITIVE;
	}
	return SQL_IC_MIXED;
}

static SQLUINTEGER SQLR_ScrollConcurrency(CONN *conn) {

	SQLUINTEGER	retval=0;

	// get what the backend supports
	const char	*ssc=
		conn->con->getDatabaseFeature(
				"scroll_concurrencies");
	if (!ssc) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(ssc,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"READ_ONLY")) {
			retval|=SQL_SCCO_READ_ONLY;
		} else if (!charstring::compare(f,"LOCK")) {
			retval|=SQL_SCCO_LOCK;
		} else if (!charstring::compare(f,"OPT_ROWVER")) {
			retval|=SQL_SCCO_OPT_ROWVER;
		} else if (!charstring::compare(f,"OPT_VALUES")) {
			retval|=SQL_SCCO_OPT_VALUES;
		}
		delete[] parts[i];
	}
	delete[] parts;

	// keep only what sqlrelay currently supports
	retval&=SQL_SCCO_READ_ONLY;

	return retval;
}

static SQLUSMALLINT SQLR_TxnCapable(CONN *conn) {
	if (!sqlrconnection::isYes(
		conn->con->getDatabaseFeature(
			"supports_transactions"))) {
		return SQL_TC_NONE;
	} else if (SQLR_FeatureContains(conn,
			"transaction_ddl_dml",
			"DDL_AND_DML")) {
		return SQL_TC_ALL;
	} else if (SQLR_FeatureContains(conn,
			"data_definition_transaction_behavior",
			"CAUSES_COMMIT")) {
		return SQL_TC_DDL_COMMIT;
	} else if (SQLR_FeatureContains(conn,
			"data_definition_transaction_behavior",
			"IGNORED_IN_TRANSACTIONS")) {
		return SQL_TC_DDL_IGNORE;
	}
	return SQL_TC_DML;
}

static SQLUINTEGER SQLR_TxnIsolationOption(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*til=
		conn->con->getDatabaseFeature(
			"isolation_levels");
	if (!til) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(til,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"READ_UNCOMMITTED")) {
			retval|=SQL_TXN_READ_UNCOMMITTED;
		} else if (!charstring::compare(f,"READ_COMMITTED")) {
			retval|=SQL_TXN_READ_COMMITTED;
		} else if (!charstring::compare(f,"REPEATABLE_READ")) {
			retval|=SQL_TXN_REPEATABLE_READ;
		} else if (!charstring::compare(f,"SERIALIZABLE")) {
			retval|=SQL_TXN_SERIALIZABLE;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUSMALLINT SQLR_NullCollation(CONN *conn) {
	if (SQLR_FeatureContains(conn,
			"null_sort_order","HIGH")) {
		return SQL_NC_HIGH;
	} else if (SQLR_FeatureContains(conn,
			"null_sort_order","AT_START")) {
		return SQL_NC_START;
	} else if (SQLR_FeatureContains(conn,
			"null_sort_order","AT_END")) {
		return SQL_NC_END;
	}
	return SQL_NC_LOW;
}

static SQLUINTEGER SQLR_CursorSensitivity(CONN *conn) {
	// mirror the backend's scroll sensitivity
	if (SQLR_FeatureContains(conn,
			"result_set_types","SCROLL_SENSITIVE")) {
		return SQL_SENSITIVE;
	}
	if (SQLR_FeatureContains(conn,
			"result_set_types","SCROLL_INSENSITIVE")) {
		return SQL_INSENSITIVE;
	}
	return SQL_UNSPECIFIED;
}

static SQLUINTEGER SQLR_AlterTable(CONN *conn) {
	SQLUINTEGER	retval=0;

	// report each operation only when its own token is present
	if (SQLR_FeatureContains(conn,
			"alter_table_operations","ADD_COLUMN")) {
		#if (ODBCVER >= 0x0200)
		retval|=SQL_AT_ADD_COLUMN;
		#endif
		#if (ODBCVER >= 0x0300)
		retval|=SQL_AT_ADD_COLUMN_SINGLE
			|SQL_AT_ADD_COLUMN_DEFAULT;
		#endif
	}
	if (SQLR_FeatureContains(conn,
			"alter_table_operations","DROP_COLUMN")) {
		#if (ODBCVER >= 0x0200)
		retval|=SQL_AT_DROP_COLUMN;
		#endif
	}
	#if (ODBCVER >= 0x0300)
	if (SQLR_FeatureContains(conn,
			"alter_table_operations","ADD_COLUMN_COLLATION")) {
		retval|=SQL_AT_ADD_COLUMN_COLLATION;
	}
	if (SQLR_FeatureContains(conn,
			"alter_table_operations","SET_COLUMN_DEFAULT")) {
		retval|=SQL_AT_SET_COLUMN_DEFAULT;
	}
	if (SQLR_FeatureContains(conn,
			"alter_table_operations","DROP_COLUMN_DEFAULT")) {
		retval|=SQL_AT_DROP_COLUMN_DEFAULT;
	}
	if (SQLR_FeatureContains(conn,
			"alter_table_operations","DROP_COLUMN_CASCADE")) {
		retval|=SQL_AT_DROP_COLUMN_CASCADE;
	}
	if (SQLR_FeatureContains(conn,
			"alter_table_operations","DROP_COLUMN_RESTRICT")) {
		retval|=SQL_AT_DROP_COLUMN_RESTRICT;
	}
	if (SQLR_FeatureContains(conn,
			"alter_table_operations","ADD_CONSTRAINT")) {
		retval|=SQL_AT_ADD_TABLE_CONSTRAINT;
	}
	if (SQLR_FeatureContains(conn,
			"alter_table_operations","CONSTRAINT_NAME_DEFINITION")) {
		retval|=SQL_AT_CONSTRAINT_NAME_DEFINITION;
	}
	if (SQLR_FeatureContains(conn,
			"alter_table_operations","CONSTRAINT_INITIALLY_DEFERRED")) {
		retval|=SQL_AT_CONSTRAINT_INITIALLY_DEFERRED;
	}
	if (SQLR_FeatureContains(conn,
			"alter_table_operations","CONSTRAINT_INITIALLY_IMMEDIATE")) {
		retval|=SQL_AT_CONSTRAINT_INITIALLY_IMMEDIATE;
	}
	if (SQLR_FeatureContains(conn,
			"alter_table_operations","CONSTRAINT_DEFERRABLE")) {
		retval|=SQL_AT_CONSTRAINT_DEFERRABLE;
	}
	if (SQLR_FeatureContains(conn,
			"alter_table_operations","CONSTRAINT_NON_DEFERRABLE")) {
		retval|=SQL_AT_CONSTRAINT_NON_DEFERRABLE;
	}
	if (SQLR_FeatureContains(conn,
			"alter_table_operations","DROP_CONSTRAINT_CASCADE")) {
		retval|=SQL_AT_DROP_TABLE_CONSTRAINT_CASCADE;
	}
	if (SQLR_FeatureContains(conn,
			"alter_table_operations","DROP_CONSTRAINT_RESTRICT")) {
		retval|=SQL_AT_DROP_TABLE_CONSTRAINT_RESTRICT;
	}
	#endif
	return retval;
}

static SQLUINTEGER SQLR_OjCapabilities(CONN *conn) {
	SQLUINTEGER	retval=0;
	if (SQLR_FeatureContains(conn,
			"outer_joins","BASIC")) {
		retval|=SQL_OJ_LEFT
			|SQL_OJ_RIGHT
			|SQL_OJ_NOT_ORDERED
			|SQL_OJ_INNER
			|SQL_OJ_ALL_COMPARISON_OPS;
	}
	if (SQLR_FeatureContains(conn,
			"outer_joins","FULL")) {
		retval|=SQL_OJ_FULL;
	}
	if (SQLR_FeatureContains(conn,
			"outer_joins","LIMITED")) {
		retval|=SQL_OJ_NESTED;
	}
	return retval;
}

static SQLUSMALLINT SQLR_OdbcSqlConformance(CONN *conn) {
	if (SQLR_FeatureContains(conn,
			"sql_grammar_levels","EXTENDED")) {
		return SQL_OSC_EXTENDED;
	} else if (SQLR_FeatureContains(conn,
			"sql_grammar_levels","CORE")) {
		return SQL_OSC_CORE;
	}
	return SQL_OSC_MINIMUM;
}

static SQLUSMALLINT SQLR_ConcatNullBehavior(CONN *conn) {
	if (sqlrconnection::isYes(
		conn->con->getDatabaseFeature(
				"null_plus_non_null_is_null"))) {
		return SQL_CB_NULL;
	}
	return SQL_CB_NON_NULL;
}

static SQLUINTEGER SQLR_ScrollOptions(CONN *conn) {

	SQLUINTEGER	retval=0;

	// get what the backend supports
	const char	*rst=
		conn->con->getDatabaseFeature("result_set_types");
	if (!rst) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(rst,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"FORWARD_ONLY")) {
			retval|=SQL_SO_FORWARD_ONLY;
		} else if (!charstring::compare(f,"SCROLL_INSENSITIVE")) {
			retval|=SQL_SO_STATIC;
		} else if (!charstring::compare(f,"SCROLL_SENSITIVE")) {
			retval|=SQL_SO_KEYSET_DRIVEN|
				SQL_SO_DYNAMIC|
				SQL_SO_MIXED;
		}
		delete[] parts[i];
	}
	delete[] parts;

	// keep only what sqlrelay currently supports
	retval&=SQL_SO_FORWARD_ONLY|SQL_SO_STATIC;

	return retval;
}

static SQLUINTEGER SQLR_ConvertFunctions(CONN *conn) {
	SQLUINTEGER	retval=SQL_FN_CVT_CAST;
	if (sqlrconnection::isYes(
		conn->con->getDatabaseFeature("supports_convert"))) {
		retval|=SQL_FN_CVT_CONVERT;
	}
	return retval;
}

static SQLUINTEGER SQLR_NumericFunctions(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*nf=
		conn->con->getDatabaseFeature("numeric_functions");
	if (!nf) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(nf,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compareIgnoringCase(f,"ABS")) {
			retval|=SQL_FN_NUM_ABS;
		} else if (!charstring::compareIgnoringCase(f,"ACOS")) {
			retval|=SQL_FN_NUM_ACOS;
		} else if (!charstring::compareIgnoringCase(f,"ASIN")) {
			retval|=SQL_FN_NUM_ASIN;
		} else if (!charstring::compareIgnoringCase(f,"ATAN")) {
			retval|=SQL_FN_NUM_ATAN;
		} else if (!charstring::compareIgnoringCase(f,"ATAN2")) {
			retval|=SQL_FN_NUM_ATAN2;
		} else if (!charstring::compareIgnoringCase(f,"CEILING")) {
			retval|=SQL_FN_NUM_CEILING;
		} else if (!charstring::compareIgnoringCase(f,"COS")) {
			retval|=SQL_FN_NUM_COS;
		} else if (!charstring::compareIgnoringCase(f,"COT")) {
			retval|=SQL_FN_NUM_COT;
		} else if (!charstring::compareIgnoringCase(f,"DEGREES")) {
			retval|=SQL_FN_NUM_DEGREES;
		} else if (!charstring::compareIgnoringCase(f,"EXP")) {
			retval|=SQL_FN_NUM_EXP;
		} else if (!charstring::compareIgnoringCase(f,"FLOOR")) {
			retval|=SQL_FN_NUM_FLOOR;
		} else if (!charstring::compareIgnoringCase(f,"LOG")) {
			retval|=SQL_FN_NUM_LOG;
		} else if (!charstring::compareIgnoringCase(f,"LOG10")) {
			retval|=SQL_FN_NUM_LOG10;
		} else if (!charstring::compareIgnoringCase(f,"MOD")) {
			retval|=SQL_FN_NUM_MOD;
		} else if (!charstring::compareIgnoringCase(f,"PI")) {
			retval|=SQL_FN_NUM_PI;
		} else if (!charstring::compareIgnoringCase(f,"POWER")) {
			retval|=SQL_FN_NUM_POWER;
		} else if (!charstring::compareIgnoringCase(f,"RADIANS")) {
			retval|=SQL_FN_NUM_RADIANS;
		} else if (!charstring::compareIgnoringCase(f,"RAND")) {
			retval|=SQL_FN_NUM_RAND;
		} else if (!charstring::compareIgnoringCase(f,"ROUND")) {
			retval|=SQL_FN_NUM_ROUND;
		} else if (!charstring::compareIgnoringCase(f,"SIGN")) {
			retval|=SQL_FN_NUM_SIGN;
		} else if (!charstring::compareIgnoringCase(f,"SIN")) {
			retval|=SQL_FN_NUM_SIN;
		} else if (!charstring::compareIgnoringCase(f,"SQRT")) {
			retval|=SQL_FN_NUM_SQRT;
		} else if (!charstring::compareIgnoringCase(f,"TAN")) {
			retval|=SQL_FN_NUM_TAN;
		} else if (!charstring::compareIgnoringCase(f,"TRUNCATE")) {
			retval|=SQL_FN_NUM_TRUNCATE;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_StringFunctions(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*sf=
		conn->con->getDatabaseFeature("string_functions");
	if (!sf) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(sf,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compareIgnoringCase(f,"CONCAT")) {
			retval|=SQL_FN_STR_CONCAT;
		} else if (!charstring::compareIgnoringCase(f,"INSERT")) {
			retval|=SQL_FN_STR_INSERT;
		} else if (!charstring::compareIgnoringCase(f,"LEFT")) {
			retval|=SQL_FN_STR_LEFT;
		} else if (!charstring::compareIgnoringCase(f,"LTRIM")) {
			retval|=SQL_FN_STR_LTRIM;
		} else if (!charstring::compareIgnoringCase(f,"LENGTH")) {
			retval|=SQL_FN_STR_LENGTH;
		} else if (!charstring::compareIgnoringCase(f,"LOCATE")) {
			retval|=SQL_FN_STR_LOCATE;
		} else if (!charstring::compareIgnoringCase(f,"LCASE")) {
			retval|=SQL_FN_STR_LCASE;
		} else if (!charstring::compareIgnoringCase(f,"REPEAT")) {
			retval|=SQL_FN_STR_REPEAT;
		} else if (!charstring::compareIgnoringCase(f,"REPLACE")) {
			retval|=SQL_FN_STR_REPLACE;
		} else if (!charstring::compareIgnoringCase(f,"RIGHT")) {
			retval|=SQL_FN_STR_RIGHT;
		} else if (!charstring::compareIgnoringCase(f,"RTRIM")) {
			retval|=SQL_FN_STR_RTRIM;
		} else if (!charstring::compareIgnoringCase(f,"SUBSTRING")) {
			retval|=SQL_FN_STR_SUBSTRING;
		} else if (!charstring::compareIgnoringCase(f,"UCASE")) {
			retval|=SQL_FN_STR_UCASE;
		} else if (!charstring::compareIgnoringCase(f,"ASCII")) {
			retval|=SQL_FN_STR_ASCII;
		} else if (!charstring::compareIgnoringCase(f,"CHAR")) {
			retval|=SQL_FN_STR_CHAR;
		} else if (!charstring::compareIgnoringCase(f,"DIFFERENCE")) {
			retval|=SQL_FN_STR_DIFFERENCE;
		} else if (!charstring::compareIgnoringCase(f,"LOCATE_2")) {
			retval|=SQL_FN_STR_LOCATE_2;
		} else if (!charstring::compareIgnoringCase(f,"SOUNDEX")) {
			retval|=SQL_FN_STR_SOUNDEX;
		} else if (!charstring::compareIgnoringCase(f,"SPACE")) {
			retval|=SQL_FN_STR_SPACE;
		#if (ODBCVER >= 0x0300)
		} else if (!charstring::compareIgnoringCase(f,"BIT_LENGTH")) {
			retval|=SQL_FN_STR_BIT_LENGTH;
		} else if (!charstring::compareIgnoringCase(f,"CHAR_LENGTH")) {
			retval|=SQL_FN_STR_CHAR_LENGTH;
		} else if (!charstring::compareIgnoringCase(f,"CHARACTER_LENGTH")) {
			retval|=SQL_FN_STR_CHARACTER_LENGTH;
		} else if (!charstring::compareIgnoringCase(f,"OCTET_LENGTH")) {
			retval|=SQL_FN_STR_OCTET_LENGTH;
		} else if (!charstring::compareIgnoringCase(f,"POSITION")) {
			retval|=SQL_FN_STR_POSITION;
		#endif
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_SystemFunctions(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*sf=
		conn->con->getDatabaseFeature("system_functions");
	if (!sf) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(sf,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compareIgnoringCase(f,"USER") ||
			!charstring::compareIgnoringCase(f,"USERNAME")) {
			retval|=SQL_FN_SYS_USERNAME;
		} else if (!charstring::compareIgnoringCase(f,"DBNAME") ||
			!charstring::compareIgnoringCase(f,"DATABASE")) {
			retval|=SQL_FN_SYS_DBNAME;
		} else if (!charstring::compareIgnoringCase(f,"IFNULL")) {
			retval|=SQL_FN_SYS_IFNULL;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_TimedateFunctions(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*tf=
		conn->con->getDatabaseFeature("time_date_functions");
	if (!tf) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(tf,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compareIgnoringCase(f,"NOW")) {
			retval|=SQL_FN_TD_NOW;
		} else if (!charstring::compareIgnoringCase(f,"CURDATE")) {
			retval|=SQL_FN_TD_CURDATE;
		} else if (!charstring::compareIgnoringCase(f,"DAYOFMONTH")) {
			retval|=SQL_FN_TD_DAYOFMONTH;
		} else if (!charstring::compareIgnoringCase(f,"DAYOFWEEK")) {
			retval|=SQL_FN_TD_DAYOFWEEK;
		} else if (!charstring::compareIgnoringCase(f,"DAYOFYEAR")) {
			retval|=SQL_FN_TD_DAYOFYEAR;
		} else if (!charstring::compareIgnoringCase(f,"MONTH")) {
			retval|=SQL_FN_TD_MONTH;
		} else if (!charstring::compareIgnoringCase(f,"QUARTER")) {
			retval|=SQL_FN_TD_QUARTER;
		} else if (!charstring::compareIgnoringCase(f,"WEEK")) {
			retval|=SQL_FN_TD_WEEK;
		} else if (!charstring::compareIgnoringCase(f,"YEAR")) {
			retval|=SQL_FN_TD_YEAR;
		} else if (!charstring::compareIgnoringCase(f,"CURTIME")) {
			retval|=SQL_FN_TD_CURTIME;
		} else if (!charstring::compareIgnoringCase(f,"HOUR")) {
			retval|=SQL_FN_TD_HOUR;
		} else if (!charstring::compareIgnoringCase(f,"MINUTE")) {
			retval|=SQL_FN_TD_MINUTE;
		} else if (!charstring::compareIgnoringCase(f,"SECOND")) {
			retval|=SQL_FN_TD_SECOND;
		} else if (!charstring::compareIgnoringCase(f,"TIMESTAMPADD")) {
			retval|=SQL_FN_TD_TIMESTAMPADD;
		} else if (!charstring::compareIgnoringCase(f,"TIMESTAMPDIFF")) {
			retval|=SQL_FN_TD_TIMESTAMPDIFF;
		} else if (!charstring::compareIgnoringCase(f,"DAYNAME")) {
			retval|=SQL_FN_TD_DAYNAME;
		} else if (!charstring::compareIgnoringCase(f,"MONTHNAME")) {
			retval|=SQL_FN_TD_MONTHNAME;
		#if (ODBCVER >= 0x0300)
		} else if (!charstring::compareIgnoringCase(f,"CURRENT_DATE")) {
			retval|=SQL_FN_TD_CURRENT_DATE;
		} else if (!charstring::compareIgnoringCase(f,"CURRENT_TIME")) {
			retval|=SQL_FN_TD_CURRENT_TIME;
		} else if (!charstring::compareIgnoringCase(f,"CURRENT_TIMESTAMP")) {
			retval|=SQL_FN_TD_CURRENT_TIMESTAMP;
		} else if (!charstring::compareIgnoringCase(f,"EXTRACT")) {
			retval|=SQL_FN_TD_EXTRACT;
		#endif
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUSMALLINT SQLR_CorrelationName(CONN *conn) {
	if (!SQLR_FeatureContains(conn,
			"table_correlation_names","BASIC")) {
		return SQL_CN_NONE;
	} else if (SQLR_FeatureContains(conn,
			"table_correlation_names","DIFFERENT")) {
		return SQL_CN_DIFFERENT;
	}
	return SQL_CN_ANY;
}

static SQLUSMALLINT SQLR_NonNullableColumns(CONN *conn) {
	if (sqlrconnection::isYes(
		conn->con->getDatabaseFeature(
				"supports_non_nullable_columns"))) {
		return SQL_NNC_NON_NULL;
	}
	return SQL_NNC_NULL;
}

static SQLUINTEGER SQLR_LockTypes(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*lt=
		conn->con->getDatabaseFeature("lock_types");
	if (!lt) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(lt,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"NO_CHANGE")) {
			retval|=SQL_LCK_NO_CHANGE;
		} else if (!charstring::compare(f,"EXCLUSIVE")) {
			retval|=SQL_LCK_EXCLUSIVE;
		} else if (!charstring::compare(f,"UNLOCK")) {
			retval|=SQL_LCK_UNLOCK;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_PositionedStatements(CONN *conn) {
	SQLUINTEGER	retval=0;
	if (SQLR_FeatureContains(conn,
			"where_current_of_operations","DELETE")) {
		retval|=SQL_PS_POSITIONED_DELETE;
	}
	if (SQLR_FeatureContains(conn,
			"where_current_of_operations","UPDATE")) {
		retval|=SQL_PS_POSITIONED_UPDATE;
	}
	return retval;
}

static bool SQLR_FeatureContains(CONN *conn,
				const char *feature,
				const char *target) {
	const char	*value=conn->con->getDatabaseFeature(feature);
	if (!value) {
		return false;
	}
	char		**parts;
	uint64_t	partcount;
	charstring::split(value,",",true,&parts,&partcount);
	bool	retval=false;
	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		if (!charstring::compare(parts[i],target)) {
			retval=true;
		}
		delete[] parts[i];
	}
	delete[] parts;
	return retval;
}

static SQLUINTEGER SQLR_StaticSensitivity(CONN *conn) {

	SQLUINTEGER	retval=0;

	// get what the backend detects in static cursors
	if (SQLR_FeatureContains(conn,
			"inserts_are_detected",
			"SCROLL_INSENSITIVE")) {
		retval|=SQL_SS_ADDITIONS;
	}
	if (SQLR_FeatureContains(conn,
			"deletes_are_detected",
			"SCROLL_INSENSITIVE")) {
		retval|=SQL_SS_DELETIONS;
	}
	if (SQLR_FeatureContains(conn,
			"updates_are_detected",
			"SCROLL_INSENSITIVE")) {
		retval|=SQL_SS_UPDATES;
	}

	// keep only what sqlrelay currently supports
	// (sqlrelay doesn't currently support SCROLL_INSENSITIVE, so it
	// doesn't currently support any of these sensitivity options)
	retval&=SQL_SS_ADDITIONS|SQL_SS_DELETIONS|SQL_SS_UPDATES;

	return retval;
}

static SQLUSMALLINT SQLR_FileUsage(CONN *conn) {
	if (SQLR_FeatureContains(conn,
			"local_file_usage","LOCAL_FILE_PER_TABLE")) {
		return SQL_FILE_TABLE;
	} else if (SQLR_FeatureContains(conn,
			"local_file_usage","LOCAL_FILES")) {
		return SQL_FILE_CATALOG;
	}
	return SQL_FILE_NOT_SUPPORTED;
}

static SQLUSMALLINT SQLR_GroupBy(CONN *conn) {
	SQLUSMALLINT	retval;
	if (!SQLR_FeatureContains(conn,
			"group_by_clauses","BASIC")) {
		retval=SQL_GB_NOT_SUPPORTED;
	} else if (SQLR_FeatureContains(conn,
			"group_by_clauses","UNRELATED")) {
		retval=SQL_GB_NO_RELATION;
	} else if (SQLR_FeatureContains(conn,
			"group_by_clauses","BEYOND_SELECT")) {
		retval=SQL_GB_GROUP_BY_CONTAINS_SELECT;
	} else {
		retval=SQL_GB_GROUP_BY_EQUALS_SELECT;
	}
	// FIXME: this isn't true for all dbs
	#if (ODBCVER >= 0x0300)
	retval|=SQL_GB_COLLATE;
	#endif
	return retval;
}

static SQLUINTEGER SQLR_OwnerUsage(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*su=
		conn->con->getDatabaseFeature("schema_usage");
	if (!su) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(su,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"DATA_MANIPULATION")) {
			retval|=SQL_SU_DML_STATEMENTS;
		} else if (!charstring::compare(f,"INDEX_DEFINITIONS")) {
			retval|=SQL_SU_INDEX_DEFINITION;
		} else if (!charstring::compare(f,"PRIVILEGE_DEFINITIONS")) {
			retval|=SQL_SU_PRIVILEGE_DEFINITION;
		} else if (!charstring::compare(f,"PROCEDURE_CALLS")) {
			retval|=SQL_SU_PROCEDURE_INVOCATION;
		} else if (!charstring::compare(f,"TABLE_DEFINITIONS")) {
			retval|=SQL_SU_TABLE_DEFINITION;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_QualifierUsage(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*cu=
		conn->con->getDatabaseFeature("catalog_usage");
	if (!cu) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(cu,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"DATA_MANIPULATION")) {
			retval|=SQL_CU_DML_STATEMENTS;
		} else if (!charstring::compare(f,"INDEX_DEFINITIONS")) {
			retval|=SQL_CU_INDEX_DEFINITION;
		} else if (!charstring::compare(f,"PRIVILEGE_DEFINITIONS")) {
			retval|=SQL_CU_PRIVILEGE_DEFINITION;
		} else if (!charstring::compare(f,"PROCEDURE_CALLS")) {
			retval|=SQL_CU_PROCEDURE_INVOCATION;
		} else if (!charstring::compare(f,"TABLE_DEFINITIONS")) {
			retval|=SQL_CU_TABLE_DEFINITION;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUSMALLINT SQLR_QuotedIdentifierCase(CONN *conn) {
	if (SQLR_FeatureContains(conn,
			"quoted_identifier_case_storage","UPPER")) {
		return SQL_IC_UPPER;
	} else if (SQLR_FeatureContains(conn,
			"quoted_identifier_case_storage","LOWER")) {
		return SQL_IC_LOWER;
	} else if (SQLR_FeatureContains(conn,
			"quoted_identifier_case_storage","SENSITIVE")) {
		return SQL_IC_SENSITIVE;
	}
	return SQL_IC_MIXED;
}

static SQLUINTEGER SQLR_Subqueries(CONN *conn) {
	SQLUINTEGER	retval=0;
	if (sqlrconnection::isYes(
		conn->con->getDatabaseFeature(
			"supports_correlated_subqueries"))) {
		retval|=SQL_SQ_CORRELATED_SUBQUERIES;
	}
	if (SQLR_FeatureContains(conn,
			"subquery_usage","COMPARISONS")) {
		retval|=SQL_SQ_COMPARISON;
	}
	if (SQLR_FeatureContains(conn,
			"subquery_usage","EXISTS")) {
		retval|=SQL_SQ_EXISTS;
	}
	if (SQLR_FeatureContains(conn,
			"subquery_usage","INS")) {
		retval|=SQL_SQ_IN;
	}
	if (SQLR_FeatureContains(conn,
			"subquery_usage","QUANTIFIEDS")) {
		retval|=SQL_SQ_QUANTIFIED;
	}
	return retval;
}

static SQLUINTEGER SQLR_UnionSupport(CONN *conn) {
	SQLUINTEGER	retval=0;
	if (SQLR_FeatureContains(conn,
			"union_clauses","UNION")) {
		retval|=SQL_U_UNION;
	}
	if (SQLR_FeatureContains(conn,
			"union_clauses","UNION_ALL")) {
		retval|=SQL_U_UNION_ALL;
	}
	return retval;
}

static SQLUINTEGER SQLR_TimeDateAddIntervals(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*tdai=
		conn->con->getDatabaseFeature("time_date_add_intervals");
	if (!tdai) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(tdai,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"FRAC_SECOND")) {
			retval|=SQL_FN_TSI_FRAC_SECOND;
		} else if (!charstring::compare(f,"SECOND")) {
			retval|=SQL_FN_TSI_SECOND;
		} else if (!charstring::compare(f,"MINUTE")) {
			retval|=SQL_FN_TSI_MINUTE;
		} else if (!charstring::compare(f,"HOUR")) {
			retval|=SQL_FN_TSI_HOUR;
		} else if (!charstring::compare(f,"DAY")) {
			retval|=SQL_FN_TSI_DAY;
		} else if (!charstring::compare(f,"WEEK")) {
			retval|=SQL_FN_TSI_WEEK;
		} else if (!charstring::compare(f,"MONTH")) {
			retval|=SQL_FN_TSI_MONTH;
		} else if (!charstring::compare(f,"QUARTER")) {
			retval|=SQL_FN_TSI_QUARTER;
		} else if (!charstring::compare(f,"YEAR")) {
			retval|=SQL_FN_TSI_YEAR;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_TimeDateDiffIntervals(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*tddi=
		conn->con->getDatabaseFeature("time_date_diff_intervals");
	if (!tddi) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(tddi,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"FRAC_SECOND")) {
			retval|=SQL_FN_TSI_FRAC_SECOND;
		} else if (!charstring::compare(f,"SECOND")) {
			retval|=SQL_FN_TSI_SECOND;
		} else if (!charstring::compare(f,"MINUTE")) {
			retval|=SQL_FN_TSI_MINUTE;
		} else if (!charstring::compare(f,"HOUR")) {
			retval|=SQL_FN_TSI_HOUR;
		} else if (!charstring::compare(f,"DAY")) {
			retval|=SQL_FN_TSI_DAY;
		} else if (!charstring::compare(f,"WEEK")) {
			retval|=SQL_FN_TSI_WEEK;
		} else if (!charstring::compare(f,"MONTH")) {
			retval|=SQL_FN_TSI_MONTH;
		} else if (!charstring::compare(f,"QUARTER")) {
			retval|=SQL_FN_TSI_QUARTER;
		} else if (!charstring::compare(f,"YEAR")) {
			retval|=SQL_FN_TSI_YEAR;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUSMALLINT SQLR_QualifierLocation(CONN *conn) {
	if (sqlrconnection::isYes(
		conn->con->getDatabaseFeature("is_catalog_at_start"))) {
		return SQL_CL_START;
	}
	return SQL_CL_END;
}

static SQLUINTEGER SQLR_AlterDomain(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*ad=
		conn->con->getDatabaseFeature("alter_domain_clauses");
	if (!ad) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(ad,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(
				f,"ADD_DOMAIN_CONSTRAINT")) {
			retval|=SQL_AD_ADD_DOMAIN_CONSTRAINT;
		} else if (!charstring::compare(
				f,"ADD_DOMAIN_DEFAULT")) {
			retval|=SQL_AD_ADD_DOMAIN_DEFAULT;
		} else if (!charstring::compare(
				f,"CONSTRAINT_NAME_DEFINITION")) {
			retval|=SQL_AD_CONSTRAINT_NAME_DEFINITION;
		} else if (!charstring::compare(
				f,"DROP_DOMAIN_CONSTRAINT")) {
			retval|=SQL_AD_DROP_DOMAIN_CONSTRAINT;
		} else if (!charstring::compare(
				f,"DROP_DOMAIN_DEFAULT")) {
			retval|=SQL_AD_DROP_DOMAIN_DEFAULT;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_SqlConformance(CONN *conn) {
	// FIXME: SQL_SC_FIPS127_2_TRANSITIONAL is another
	// possiblity, but there's no good way to determine if
	// that's supported or not
	if (SQLR_FeatureContains(conn,
			"ansi92_sql_levels","FULL")) {
		return SQL_SC_SQL92_FULL;
	} else if (SQLR_FeatureContains(conn,
			"ansi92_sql_levels","INTERMEDIATE")) {
		return SQL_SC_SQL92_INTERMEDIATE;
	} else if (SQLR_FeatureContains(conn,
			"ansi92_sql_levels","ENTRY_LEVEL")) {
		return SQL_SC_SQL92_ENTRY;
	}
	return SQL_SC_SQL92_ENTRY;
}

static SQLUINTEGER SQLR_TimeDateLiterals(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*tdl=
		conn->con->getDatabaseFeature("time_date_literals");
	if (!tdl) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(tdl,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"DATE")) {
			retval|=SQL_DL_SQL92_DATE;
		} else if (!charstring::compare(f,"TIME")) {
			retval|=SQL_DL_SQL92_TIME;
		} else if (!charstring::compare(
					f,"TIMESTAMP")) {
			retval|=SQL_DL_SQL92_TIMESTAMP;
		} else if (!charstring::compare(
					f,"INTERVAL_YEAR")) {
			retval|=SQL_DL_SQL92_INTERVAL_YEAR;
		} else if (!charstring::compare(
					f,"INTERVAL_MONTH")) {
			retval|=SQL_DL_SQL92_INTERVAL_MONTH;
		} else if (!charstring::compare(
					f,"INTERVAL_DAY")) {
			retval|=SQL_DL_SQL92_INTERVAL_DAY;
		} else if (!charstring::compare(
					f,"INTERVAL_HOUR")) {
			retval|=SQL_DL_SQL92_INTERVAL_HOUR;
		} else if (!charstring::compare(
					f,"INTERVAL_MINUTE")) {
			retval|=SQL_DL_SQL92_INTERVAL_MINUTE;
		} else if (!charstring::compare(
					f,"INTERVAL_SECOND")) {
			retval|=SQL_DL_SQL92_INTERVAL_SECOND;
		} else if (!charstring::compare(
				f,"INTERVAL_YEAR_TO_MONTH")) {
			retval|=SQL_DL_SQL92_INTERVAL_YEAR_TO_MONTH;
		} else if (!charstring::compare(
				f,"INTERVAL_DAY_TO_HOUR")) {
			retval|=SQL_DL_SQL92_INTERVAL_DAY_TO_HOUR;
		} else if (!charstring::compare(
				f,"INTERVAL_DAY_TO_MINUTE")) {
			retval|=SQL_DL_SQL92_INTERVAL_DAY_TO_MINUTE;
		} else if (!charstring::compare(
				f,"INTERVAL_DAY_TO_SECOND")) {
			retval|=SQL_DL_SQL92_INTERVAL_DAY_TO_SECOND;
		} else if (!charstring::compare(
				f,"INTERVAL_HOUR_TO_MINUTE")) {
			retval|=SQL_DL_SQL92_INTERVAL_HOUR_TO_MINUTE;
		} else if (!charstring::compare(
				f,"INTERVAL_HOUR_TO_SECOND")) {
			retval|=SQL_DL_SQL92_INTERVAL_HOUR_TO_SECOND;
		} else if (!charstring::compare(
				f,"INTERVAL_MINUTE_TO_SECOND")) {
			retval|=SQL_DL_SQL92_INTERVAL_MINUTE_TO_SECOND;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_BatchRowCount(CONN *conn) {

	SQLUINTEGER	retval=0;

	// get what the backend supports
	const char	*sbrc=
		conn->con->getDatabaseFeature(
				"batch_row_counts");
	if (!sbrc) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(sbrc,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"PROCEDURES")) {
			retval|=SQL_BRC_PROCEDURES;
		} else if (!charstring::compare(f,"EXPLICIT")) {
			retval|=SQL_BRC_EXPLICIT;
		} else if (!charstring::compare(f,"ROLLED_UP")) {
			retval|=SQL_BRC_ROLLED_UP;
		}
		delete[] parts[i];
	}
	delete[] parts;

	// keep only what sqlrelay currently supports
	retval&=SQL_BRC_PROCEDURES|SQL_BRC_EXPLICIT;

	return retval;
}

static SQLUINTEGER SQLR_BatchSupport(CONN *conn) {

	SQLUINTEGER	retval=0;

	// get what the backend supports
	const char	*sbo=
		conn->con->getDatabaseFeature(
				"batch_operations");
	if (!sbo) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(sbo,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"SELECT_EXPLICIT")) {
			retval|=SQL_BS_SELECT_EXPLICIT;
		} else if (!charstring::compare(f,"ROW_COUNT_EXPLICIT")) {
			retval|=SQL_BS_ROW_COUNT_EXPLICIT;
		} else if (!charstring::compare(f,"SELECT_PROC")) {
			retval|=SQL_BS_SELECT_PROC;
		} else if (!charstring::compare(f,"ROW_COUNT_PROC")) {
			retval|=SQL_BS_ROW_COUNT_PROC;
		}
		delete[] parts[i];
	}
	delete[] parts;

	// keep only what sqlrelay currently supports
	retval&=SQL_BS_SELECT_EXPLICIT|
		SQL_BS_ROW_COUNT_EXPLICIT|
		SQL_BS_SELECT_PROC|
		SQL_BS_ROW_COUNT_PROC;

	return retval;
}

static SQLUINTEGER SQLR_CreateAssertion(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*ca=
		conn->con->getDatabaseFeature("create_assertion_clauses");
	if (!ca) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(ca,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"CREATE_ASSERTION")) {
			retval|=SQL_CA_CREATE_ASSERTION;
		} else if (!charstring::compare(
					f,"CONSTRAINT_INITIALLY_DEFERRED")) {
			retval|=SQL_CA_CONSTRAINT_INITIALLY_DEFERRED;
		} else if (!charstring::compare(
					f,"CONSTRAINT_INITIALLY_IMMEDIATE")) {
			retval|=SQL_CA_CONSTRAINT_INITIALLY_IMMEDIATE;
		} else if (!charstring::compare(
					f,"CONSTRAINT_DEFERRABLE")) {
			retval|=SQL_CA_CONSTRAINT_DEFERRABLE;
		} else if (!charstring::compare(
					f,"CONSTRAINT_NON_DEFERRABLE")) {
			retval|=SQL_CA_CONSTRAINT_NON_DEFERRABLE;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_CreateCharacterSet(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*ccs=
		conn->con->getDatabaseFeature("create_character_set_clauses");
	if (!ccs) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(ccs,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"CREATE_CHARACTER_SET")) {
			retval|=SQL_CCS_CREATE_CHARACTER_SET;
		} else if (!charstring::compare(
					f,"COLLATE_CLAUSE")) {
			retval|=SQL_CCS_COLLATE_CLAUSE;
		} else if (!charstring::compare(
					f,"LIMITED_COLLATION")) {
			retval|=SQL_CCS_LIMITED_COLLATION;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_CreateCollation(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*ccol=
		conn->con->getDatabaseFeature("create_collation_clauses");
	if (!ccol) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(ccol,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"CREATE_COLLATION")) {
			retval|=SQL_CCOL_CREATE_COLLATION;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_CreateDomain(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*cdo=
		conn->con->getDatabaseFeature("create_domain_clauses");
	if (!cdo) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(cdo,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"CREATE_DOMAIN")) {
			retval|=SQL_CDO_CREATE_DOMAIN;
		} else if (!charstring::compare(
				f,"CONSTRAINT_NAME_DEFINITION")) {
			retval|=SQL_CDO_CONSTRAINT_NAME_DEFINITION;
		} else if (!charstring::compare(f,"DEFAULT")) {
			retval|=SQL_CDO_DEFAULT;
		} else if (!charstring::compare(f,"CONSTRAINT")) {
			retval|=SQL_CDO_CONSTRAINT;
		} else if (!charstring::compare(f,"COLLATION")) {
			retval|=SQL_CDO_COLLATION;
		} else if (!charstring::compare(
				f,"CONSTRAINT_INITIALLY_DEFERRED")) {
			retval|=SQL_CDO_CONSTRAINT_INITIALLY_DEFERRED;
		} else if (!charstring::compare(
				f,"CONSTRAINT_INITIALLY_IMMEDIATE")) {
			retval|=SQL_CDO_CONSTRAINT_INITIALLY_IMMEDIATE;
		} else if (!charstring::compare(
				f,"CONSTRAINT_DEFERRABLE")) {
			retval|=SQL_CDO_CONSTRAINT_DEFERRABLE;
		} else if (!charstring::compare(
				f,"CONSTRAINT_NON_DEFERRABLE")) {
			retval|=SQL_CDO_CONSTRAINT_NON_DEFERRABLE;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_CreateSchema(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*cs=
		conn->con->getDatabaseFeature("create_schema_clauses");
	if (!cs) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(cs,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"CREATE_SCHEMA")) {
			retval|=SQL_CS_CREATE_SCHEMA;
		} else if (!charstring::compare(
					f,"AUTHORIZATION")) {
			retval|=SQL_CS_AUTHORIZATION;
		} else if (!charstring::compare(
				f,"DEFAULT_CHARACTER_SET")) {
			retval|=SQL_CS_DEFAULT_CHARACTER_SET;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_CreateTable(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*ct=
		conn->con->getDatabaseFeature("create_table_clauses");
	if (!ct) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(ct,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"CREATE_TABLE")) {
			retval|=SQL_CT_CREATE_TABLE;
		} else if (!charstring::compare(
					f,"TABLE_CONSTRAINT")) {
			retval|=SQL_CT_TABLE_CONSTRAINT;
		} else if (!charstring::compare(
				f,"CONSTRAINT_NAME_DEFINITION")) {
			retval|=SQL_CT_CONSTRAINT_NAME_DEFINITION;
		} else if (!charstring::compare(
					f,"COMMIT_DELETE")) {
			retval|=SQL_CT_COMMIT_DELETE;
		} else if (!charstring::compare(
					f,"COMMIT_PRESERVE")) {
			retval|=SQL_CT_COMMIT_PRESERVE;
		} else if (!charstring::compare(
					f,"GLOBAL_TEMPORARY")) {
			retval|=SQL_CT_GLOBAL_TEMPORARY;
		} else if (!charstring::compare(
					f,"LOCAL_TEMPORARY")) {
			retval|=SQL_CT_LOCAL_TEMPORARY;
		} else if (!charstring::compare(
					f,"COLUMN_CONSTRAINT")) {
			retval|=SQL_CT_COLUMN_CONSTRAINT;
		} else if (!charstring::compare(
					f,"COLUMN_DEFAULT")) {
			retval|=SQL_CT_COLUMN_DEFAULT;
		} else if (!charstring::compare(
					f,"COLUMN_COLLATION")) {
			retval|=SQL_CT_COLUMN_COLLATION;
		} else if (!charstring::compare(
				f,"CONSTRAINT_INITIALLY_DEFERRED")) {
			retval|=SQL_CT_CONSTRAINT_INITIALLY_DEFERRED;
		} else if (!charstring::compare(
				f,"CONSTRAINT_INITIALLY_IMMEDIATE")) {
			retval|=SQL_CT_CONSTRAINT_INITIALLY_IMMEDIATE;
		} else if (!charstring::compare(
				f,"CONSTRAINT_DEFERRABLE")) {
			retval|=SQL_CT_CONSTRAINT_DEFERRABLE;
		} else if (!charstring::compare(
				f,"CONSTRAINT_NON_DEFERRABLE")) {
			retval|=SQL_CT_CONSTRAINT_NON_DEFERRABLE;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_CreateTranslation(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*ctr=
		conn->con->getDatabaseFeature("create_translation_clauses");
	if (!ctr) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(ctr,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"CREATE_TRANSLATION")) {
			retval|=SQL_CTR_CREATE_TRANSLATION;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_CreateView(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*cv=
		conn->con->getDatabaseFeature("create_view_clauses");
	if (!cv) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(cv,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"CREATE_VIEW")) {
			retval|=SQL_CV_CREATE_VIEW;
		} else if (!charstring::compare(
					f,"CHECK_OPTION")) {
			retval|=SQL_CV_CHECK_OPTION;
		} else if (!charstring::compare(f,"CASCADED")) {
			retval|=SQL_CV_CASCADED;
		} else if (!charstring::compare(f,"LOCAL")) {
			retval|=SQL_CV_LOCAL;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_DropAssertion(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*da=
		conn->con->getDatabaseFeature("drop_assertion_clauses");
	if (!da) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(da,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"DROP_ASSERTION")) {
			retval|=SQL_DA_DROP_ASSERTION;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_DropCharacterSet(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*dcs=
		conn->con->getDatabaseFeature("drop_character_set_clauses");
	if (!dcs) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(dcs,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"DROP_CHARACTER_SET")) {
			retval|=SQL_DCS_DROP_CHARACTER_SET;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_DropCollation(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*dc=
		conn->con->getDatabaseFeature("drop_collation_clauses");
	if (!dc) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(dc,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"DROP_COLLATION")) {
			retval|=SQL_DC_DROP_COLLATION;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_DropDomain(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*dd=
		conn->con->getDatabaseFeature("drop_domain_clauses");
	if (!dd) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(dd,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"DROP_DOMAIN")) {
			retval|=SQL_DD_DROP_DOMAIN;
		} else if (!charstring::compare(f,"CASCADE")) {
			retval|=SQL_DD_CASCADE;
		} else if (!charstring::compare(f,"RESTRICT")) {
			retval|=SQL_DD_RESTRICT;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_DropSchema(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*ds=
		conn->con->getDatabaseFeature("drop_schema_clauses");
	if (!ds) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(ds,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"DROP_SCHEMA")) {
			retval|=SQL_DS_DROP_SCHEMA;
		} else if (!charstring::compare(f,"CASCADE")) {
			retval|=SQL_DS_CASCADE;
		} else if (!charstring::compare(f,"RESTRICT")) {
			retval|=SQL_DS_RESTRICT;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_DropTable(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*dt=
		conn->con->getDatabaseFeature("drop_table_clauses");
	if (!dt) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(dt,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"DROP_TABLE")) {
			retval|=SQL_DT_DROP_TABLE;
		} else if (!charstring::compare(f,"CASCADE")) {
			retval|=SQL_DT_CASCADE;
		} else if (!charstring::compare(f,"RESTRICT")) {
			retval|=SQL_DT_RESTRICT;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_DropTranslation(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*dtr=
		conn->con->getDatabaseFeature("drop_translation_clauses");
	if (!dtr) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(dtr,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"DROP_TRANSLATION")) {
			retval|=SQL_DTR_DROP_TRANSLATION;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_DropView(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*dv=
		conn->con->getDatabaseFeature("drop_view_clauses");
	if (!dv) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(dv,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"DROP_VIEW")) {
			retval|=SQL_DV_DROP_VIEW;
		} else if (!charstring::compare(f,"CASCADE")) {
			retval|=SQL_DV_CASCADE;
		} else if (!charstring::compare(f,"RESTRICT")) {
			retval|=SQL_DV_RESTRICT;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_ForwardOnlyCursorAttributes1(CONN *conn) {

	SQLUINTEGER	retval=0;

	// get what the backend supports
	const char	*foca=
		conn->con->getDatabaseFeature(
				"forward_only_cursor_attributes");
	if (!foca) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(foca,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"NEXT")) {
			retval|=SQL_CA1_NEXT;
		} else if (!charstring::compare(f,"ABSOLUTE")) {
			retval|=SQL_CA1_ABSOLUTE;
		} else if (!charstring::compare(f,"RELATIVE")) {
			retval|=SQL_CA1_RELATIVE;
		} else if (!charstring::compare(f,"BOOKMARK")) {
			retval|=SQL_CA1_BOOKMARK;
		} else if (!charstring::compare(f,"LOCK_NO_CHANGE")) {
			retval|=SQL_CA1_LOCK_NO_CHANGE;
		} else if (!charstring::compare(f,"LOCK_EXCLUSIVE")) {
			retval|=SQL_CA1_LOCK_EXCLUSIVE;
		} else if (!charstring::compare(f,"LOCK_UNLOCK")) {
			retval|=SQL_CA1_LOCK_UNLOCK;
		} else if (!charstring::compare(f,"POS_POSITION")) {
			retval|=SQL_CA1_POS_POSITION;
		} else if (!charstring::compare(f,"POS_UPDATE")) {
			retval|=SQL_CA1_POS_UPDATE;
		} else if (!charstring::compare(f,"POS_DELETE")) {
			retval|=SQL_CA1_POS_DELETE;
		} else if (!charstring::compare(f,"POS_REFRESH")) {
			retval|=SQL_CA1_POS_REFRESH;
		} else if (!charstring::compare(f,"POSITIONED_UPDATE")) {
			retval|=SQL_CA1_POSITIONED_UPDATE;
		} else if (!charstring::compare(f,"POSITIONED_DELETE")) {
			retval|=SQL_CA1_POSITIONED_DELETE;
		} else if (!charstring::compare(f,"SELECT_FOR_UPDATE")) {
			retval|=SQL_CA1_SELECT_FOR_UPDATE;
		} else if (!charstring::compare(f,"BULK_ADD")) {
			retval|=SQL_CA1_BULK_ADD;
		} else if (!charstring::compare(f,"BULK_UPDATE_BY_BOOKMARK")) {
			retval|=SQL_CA1_BULK_UPDATE_BY_BOOKMARK;
		} else if (!charstring::compare(f,"BULK_DELETE_BY_BOOKMARK")) {
			retval|=SQL_CA1_BULK_DELETE_BY_BOOKMARK;
		} else if (!charstring::compare(f,"BULK_FETCH_BY_BOOKMARK")) {
			retval|=SQL_CA1_BULK_FETCH_BY_BOOKMARK;
		}
		delete[] parts[i];
	}
	delete[] parts;

	// FIXME: keep only what sqlrelay currently supports

	return retval;
}

static SQLUINTEGER SQLR_ForwardOnlyCursorAttributes2(CONN *conn) {

	SQLUINTEGER	retval=0;

	// get what the backend supports
	const char	*foca=
		conn->con->getDatabaseFeature(
				"forward_only_cursor_attributes");
	if (!foca) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(foca,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"READ_ONLY_CONCURRENCY")) {
			retval|=SQL_CA2_READ_ONLY_CONCURRENCY;
		} else if (!charstring::compare(f,"LOCK_CONCURRENCY")) {
			retval|=SQL_CA2_LOCK_CONCURRENCY;
		} else if (!charstring::compare(f,"OPT_ROWVER_CONCURRENCY")) {
			retval|=SQL_CA2_OPT_ROWVER_CONCURRENCY;
		} else if (!charstring::compare(f,"OPT_VALUES_CONCURRENCY")) {
			retval|=SQL_CA2_OPT_VALUES_CONCURRENCY;
		} else if (!charstring::compare(f,"SENSITIVITY_ADDITIONS")) {
			retval|=SQL_CA2_SENSITIVITY_ADDITIONS;
		} else if (!charstring::compare(f,"SENSITIVITY_DELETIONS")) {
			retval|=SQL_CA2_SENSITIVITY_DELETIONS;
		} else if (!charstring::compare(f,"SENSITIVITY_UPDATES")) {
			retval|=SQL_CA2_SENSITIVITY_UPDATES;
		} else if (!charstring::compare(f,"MAX_ROWS_SELECT")) {
			retval|=SQL_CA2_MAX_ROWS_SELECT;
		} else if (!charstring::compare(f,"MAX_ROWS_INSERT")) {
			retval|=SQL_CA2_MAX_ROWS_INSERT;
		} else if (!charstring::compare(f,"MAX_ROWS_DELETE")) {
			retval|=SQL_CA2_MAX_ROWS_DELETE;
		} else if (!charstring::compare(f,"MAX_ROWS_UPDATE")) {
			retval|=SQL_CA2_MAX_ROWS_UPDATE;
		} else if (!charstring::compare(f,"MAX_ROWS_CATALOG")) {
			retval|=SQL_CA2_MAX_ROWS_CATALOG;
		} else if (!charstring::compare(f,"CRC_EXACT")) {
			retval|=SQL_CA2_CRC_EXACT;
		} else if (!charstring::compare(f,"CRC_APPROXIMATE")) {
			retval|=SQL_CA2_CRC_APPROXIMATE;
		} else if (!charstring::compare(f,"SIMULATE_NON_UNIQUE")) {
			retval|=SQL_CA2_SIMULATE_NON_UNIQUE;
		} else if (!charstring::compare(f,"SIMULATE_TRY_UNIQUE")) {
			retval|=SQL_CA2_SIMULATE_TRY_UNIQUE;
		} else if (!charstring::compare(f,"SIMULATE_UNIQUE")) {
			retval|=SQL_CA2_SIMULATE_UNIQUE;
		}
		delete[] parts[i];
	}
	delete[] parts;

	// keep only what sqlrelay currently supports
	retval&=SQL_CA2_READ_ONLY_CONCURRENCY;

	return retval;
}

static SQLUINTEGER SQLR_IndexKeywords(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*ik=
		conn->con->getDatabaseFeature("index_keywords");
	if (!ik) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(ik,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"ASC")) {
			retval|=SQL_IK_ASC;
		} else if (!charstring::compare(f,"DESC")) {
			retval|=SQL_IK_DESC;
		} else if (!charstring::compare(f,"ALL")) {
			retval|=SQL_IK_ALL;
		} else if (!charstring::compare(f,"NONE")) {
			retval|=SQL_IK_NONE;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_InfoSchemaViews(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*isv=
		conn->con->getDatabaseFeature("info_schema_views");
	if (!isv) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(isv,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"ASSERTIONS")) {
			retval|=SQL_ISV_ASSERTIONS;
		} else if (!charstring::compare(
				f,"CHARACTER_SETS")) {
			retval|=SQL_ISV_CHARACTER_SETS;
		} else if (!charstring::compare(
				f,"CHECK_CONSTRAINTS")) {
			retval|=SQL_ISV_CHECK_CONSTRAINTS;
		} else if (!charstring::compare(
					f,"COLLATIONS")) {
			retval|=SQL_ISV_COLLATIONS;
		} else if (!charstring::compare(
				f,"COLUMN_DOMAIN_USAGE")) {
			retval|=SQL_ISV_COLUMN_DOMAIN_USAGE;
		} else if (!charstring::compare(
				f,"COLUMN_PRIVILEGES")) {
			retval|=SQL_ISV_COLUMN_PRIVILEGES;
		} else if (!charstring::compare(f,"COLUMNS")) {
			retval|=SQL_ISV_COLUMNS;
		} else if (!charstring::compare(
				f,"CONSTRAINT_COLUMN_USAGE")) {
			retval|=SQL_ISV_CONSTRAINT_COLUMN_USAGE;
		} else if (!charstring::compare(
				f,"CONSTRAINT_TABLE_USAGE")) {
			retval|=SQL_ISV_CONSTRAINT_TABLE_USAGE;
		} else if (!charstring::compare(
				f,"DOMAIN_CONSTRAINTS")) {
			retval|=SQL_ISV_DOMAIN_CONSTRAINTS;
		} else if (!charstring::compare(f,"DOMAINS")) {
			retval|=SQL_ISV_DOMAINS;
		} else if (!charstring::compare(
				f,"KEY_COLUMN_USAGE")) {
			retval|=SQL_ISV_KEY_COLUMN_USAGE;
		} else if (!charstring::compare(
				f,"REFERENTIAL_CONSTRAINTS")) {
			retval|=SQL_ISV_REFERENTIAL_CONSTRAINTS;
		} else if (!charstring::compare(f,"SCHEMATA")) {
			retval|=SQL_ISV_SCHEMATA;
		} else if (!charstring::compare(
				f,"SQL_LANGUAGES")) {
			retval|=SQL_ISV_SQL_LANGUAGES;
		} else if (!charstring::compare(
				f,"TABLE_CONSTRAINTS")) {
			retval|=SQL_ISV_TABLE_CONSTRAINTS;
		} else if (!charstring::compare(
				f,"TABLE_PRIVILEGES")) {
			retval|=SQL_ISV_TABLE_PRIVILEGES;
		} else if (!charstring::compare(f,"TABLES")) {
			retval|=SQL_ISV_TABLES;
		} else if (!charstring::compare(
				f,"TRANSLATIONS")) {
			retval|=SQL_ISV_TRANSLATIONS;
		} else if (!charstring::compare(
				f,"USAGE_PRIVILEGES")) {
			retval|=SQL_ISV_USAGE_PRIVILEGES;
		} else if (!charstring::compare(
				f,"VIEW_COLUMN_USAGE")) {
			retval|=SQL_ISV_VIEW_COLUMN_USAGE;
		} else if (!charstring::compare(
				f,"VIEW_TABLE_USAGE")) {
			retval|=SQL_ISV_VIEW_TABLE_USAGE;
		} else if (!charstring::compare(f,"VIEWS")) {
			retval|=SQL_ISV_VIEWS;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_Sql92DatetimeFunctions(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*tf=
		conn->con->getDatabaseFeature("time_date_functions");
	if (!tf) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(tf,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compareIgnoringCase(f,"CURRENT_DATE")) {
			retval|=SQL_SDF_CURRENT_DATE;
		} else if (!charstring::compareIgnoringCase(f,"CURRENT_TIME")) {
			retval|=SQL_SDF_CURRENT_TIME;
		} else if (!charstring::compareIgnoringCase(f,"CURRENT_TIMESTAMP")) {
			retval|=SQL_SDF_CURRENT_TIMESTAMP;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_ForeignKeyDeleteRules(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*fkdr=
		conn->con->getDatabaseFeature(
			"foreign_key_delete_rules");
	if (!fkdr) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(fkdr,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"CASCADE")) {
			retval|=SQL_SFKD_CASCADE;
		} else if (!charstring::compare(
					f,"NO_ACTION")) {
			retval|=SQL_SFKD_NO_ACTION;
		} else if (!charstring::compare(
					f,"SET_DEFAULT")) {
			retval|=SQL_SFKD_SET_DEFAULT;
		} else if (!charstring::compare(
					f,"SET_NULL")) {
			retval|=SQL_SFKD_SET_NULL;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_ForeignKeyUpdateRules(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*fkur=
		conn->con->getDatabaseFeature(
			"foreign_key_update_rules");
	if (!fkur) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(fkur,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"CASCADE")) {
			retval|=SQL_SFKU_CASCADE;
		} else if (!charstring::compare(
					f,"NO_ACTION")) {
			retval|=SQL_SFKU_NO_ACTION;
		} else if (!charstring::compare(
					f,"SET_DEFAULT")) {
			retval|=SQL_SFKU_SET_DEFAULT;
		} else if (!charstring::compare(
					f,"SET_NULL")) {
			retval|=SQL_SFKU_SET_NULL;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_Grant(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*g=
		conn->con->getDatabaseFeature("grant_clauses");
	if (!g) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(g,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"DELETE_TABLE")) {
			retval|=SQL_SG_DELETE_TABLE;
		} else if (!charstring::compare(
				f,"INSERT_COLUMN")) {
			retval|=SQL_SG_INSERT_COLUMN;
		} else if (!charstring::compare(
				f,"INSERT_TABLE")) {
			retval|=SQL_SG_INSERT_TABLE;
		} else if (!charstring::compare(
				f,"REFERENCES_TABLE")) {
			retval|=SQL_SG_REFERENCES_TABLE;
		} else if (!charstring::compare(
				f,"REFERENCES_COLUMN")) {
			retval|=SQL_SG_REFERENCES_COLUMN;
		} else if (!charstring::compare(
				f,"SELECT_TABLE")) {
			retval|=SQL_SG_SELECT_TABLE;
		} else if (!charstring::compare(
				f,"UPDATE_COLUMN")) {
			retval|=SQL_SG_UPDATE_COLUMN;
		} else if (!charstring::compare(
				f,"UPDATE_TABLE")) {
			retval|=SQL_SG_UPDATE_TABLE;
		} else if (!charstring::compare(
				f,"USAGE_ON_DOMAIN")) {
			retval|=SQL_SG_USAGE_ON_DOMAIN;
		} else if (!charstring::compare(
				f,"USAGE_ON_CHARACTER_SET")) {
			retval|=SQL_SG_USAGE_ON_CHARACTER_SET;
		} else if (!charstring::compare(
				f,"USAGE_ON_COLLATION")) {
			retval|=SQL_SG_USAGE_ON_COLLATION;
		} else if (!charstring::compare(
				f,"USAGE_ON_TRANSLATION")) {
			retval|=SQL_SG_USAGE_ON_TRANSLATION;
		} else if (!charstring::compare(
				f,"WITH_GRANT_OPTION")) {
			retval|=SQL_SG_WITH_GRANT_OPTION;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_Sql92NumericValueFunctions(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*sf=
		conn->con->getDatabaseFeature("string_functions");
	if (sf) {

		char		**parts;
		uint64_t	partcount;
		charstring::split(sf,",",true,&parts,&partcount);

		for (uint64_t i=0; i<partcount; i++) {
			charstring::strip(parts[i],' ');
			const char	*f=parts[i];
			if (!charstring::compareIgnoringCase(f,"BIT_LENGTH")) {
				retval|=SQL_SNVF_BIT_LENGTH;
			} else if (!charstring::compare(
						f,"CHAR_LENGTH")) {
				retval|=SQL_SNVF_CHAR_LENGTH;
			} else if (!charstring::compare(
						f,"CHARACTER_LENGTH")) {
				retval|=SQL_SNVF_CHARACTER_LENGTH;
			} else if (!charstring::compare(
						f,"OCTET_LENGTH")) {
				retval|=SQL_SNVF_OCTET_LENGTH;
			} else if (!charstring::compareIgnoringCase(f,"POSITION")) {
				retval|=SQL_SNVF_POSITION;
			}
			delete[] parts[i];
		}
		delete[] parts;
	}

	const char	*tf=
		conn->con->getDatabaseFeature("time_date_functions");
	if (tf) {

		char		**parts;
		uint64_t	partcount;
		charstring::split(tf,",",true,&parts,&partcount);

		for (uint64_t i=0; i<partcount; i++) {
			charstring::strip(parts[i],' ');
			const char	*f=parts[i];
			if (!charstring::compareIgnoringCase(f,"EXTRACT")) {
				retval|=SQL_SNVF_EXTRACT;
			}
			delete[] parts[i];
		}
		delete[] parts;
	}

	return retval;
}

static SQLUINTEGER SQLR_Predicates(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*p=
		conn->con->getDatabaseFeature("predicates");
	if (!p) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(p,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"BETWEEN")) {
			retval|=SQL_SP_BETWEEN;
		} else if (!charstring::compare(
					f,"COMPARISON")) {
			retval|=SQL_SP_COMPARISON;
		} else if (!charstring::compare(f,"EXISTS")) {
			retval|=SQL_SP_EXISTS;
		} else if (!charstring::compare(f,"IN")) {
			retval|=SQL_SP_IN;
		} else if (!charstring::compare(
					f,"ISNOTNULL")) {
			retval|=SQL_SP_ISNOTNULL;
		} else if (!charstring::compare(f,"ISNULL")) {
			retval|=SQL_SP_ISNULL;
		} else if (!charstring::compare(f,"LIKE")) {
			retval|=SQL_SP_LIKE;
		} else if (!charstring::compare(
					f,"MATCH_FULL")) {
			retval|=SQL_SP_MATCH_FULL;
		} else if (!charstring::compare(
				f,"MATCH_PARTIAL")) {
			retval|=SQL_SP_MATCH_PARTIAL;
		} else if (!charstring::compare(
				f,"MATCH_UNIQUE_FULL")) {
			retval|=SQL_SP_MATCH_UNIQUE_FULL;
		} else if (!charstring::compare(
				f,"MATCH_UNIQUE_PARTIAL")) {
			retval|=SQL_SP_MATCH_UNIQUE_PARTIAL;
		} else if (!charstring::compare(f,"OVERLAPS")) {
			retval|=SQL_SP_OVERLAPS;
		} else if (!charstring::compare(
				f,"QUANTIFIED_COMPARISON")) {
			retval|=SQL_SP_QUANTIFIED_COMPARISON;
		} else if (!charstring::compare(f,"UNIQUE")) {
			retval|=SQL_SP_UNIQUE;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_RelationalJoinOperators(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*rjo=
		conn->con->getDatabaseFeature(
		"relational_join_operators");
	if (!rjo) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(rjo,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(
				f,"CORRESPONDING_CLAUSE")) {
			retval|=SQL_SRJO_CORRESPONDING_CLAUSE;
		} else if (!charstring::compare(
					f,"CROSS_JOIN")) {
			retval|=SQL_SRJO_CROSS_JOIN;
		} else if (!charstring::compare(
					f,"EXCEPT_JOIN")) {
			retval|=SQL_SRJO_EXCEPT_JOIN;
		} else if (!charstring::compare(
				f,"FULL_OUTER_JOIN")) {
			retval|=SQL_SRJO_FULL_OUTER_JOIN;
		} else if (!charstring::compare(
					f,"INNER_JOIN")) {
			retval|=SQL_SRJO_INNER_JOIN;
		} else if (!charstring::compare(
				f,"INTERSECT_JOIN")) {
			retval|=SQL_SRJO_INTERSECT_JOIN;
		} else if (!charstring::compare(
				f,"LEFT_OUTER_JOIN")) {
			retval|=SQL_SRJO_LEFT_OUTER_JOIN;
		} else if (!charstring::compare(
				f,"NATURAL_JOIN")) {
			retval|=SQL_SRJO_NATURAL_JOIN;
		} else if (!charstring::compare(
				f,"RIGHT_OUTER_JOIN")) {
			retval|=SQL_SRJO_RIGHT_OUTER_JOIN;
		} else if (!charstring::compare(
					f,"UNION_JOIN")) {
			retval|=SQL_SRJO_UNION_JOIN;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_Revoke(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*r=
		conn->con->getDatabaseFeature("revoke_clauses");
	if (!r) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(r,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"CASCADE")) {
			retval|=SQL_SR_CASCADE;
		} else if (!charstring::compare(
				f,"DELETE_TABLE")) {
			retval|=SQL_SR_DELETE_TABLE;
		} else if (!charstring::compare(
				f,"GRANT_OPTION_FOR")) {
			retval|=SQL_SR_GRANT_OPTION_FOR;
		} else if (!charstring::compare(
				f,"INSERT_COLUMN")) {
			retval|=SQL_SR_INSERT_COLUMN;
		} else if (!charstring::compare(
				f,"INSERT_TABLE")) {
			retval|=SQL_SR_INSERT_TABLE;
		} else if (!charstring::compare(
				f,"REFERENCES_COLUMN")) {
			retval|=SQL_SR_REFERENCES_COLUMN;
		} else if (!charstring::compare(
				f,"REFERENCES_TABLE")) {
			retval|=SQL_SR_REFERENCES_TABLE;
		} else if (!charstring::compare(f,"RESTRICT")) {
			retval|=SQL_SR_RESTRICT;
		} else if (!charstring::compare(
				f,"SELECT_TABLE")) {
			retval|=SQL_SR_SELECT_TABLE;
		} else if (!charstring::compare(
				f,"UPDATE_COLUMN")) {
			retval|=SQL_SR_UPDATE_COLUMN;
		} else if (!charstring::compare(
				f,"UPDATE_TABLE")) {
			retval|=SQL_SR_UPDATE_TABLE;
		} else if (!charstring::compare(
				f,"USAGE_ON_DOMAIN")) {
			retval|=SQL_SR_USAGE_ON_DOMAIN;
		} else if (!charstring::compare(
				f,"USAGE_ON_CHARACTER_SET")) {
			retval|=SQL_SR_USAGE_ON_CHARACTER_SET;
		} else if (!charstring::compare(
				f,"USAGE_ON_COLLATION")) {
			retval|=SQL_SR_USAGE_ON_COLLATION;
		} else if (!charstring::compare(
				f,"USAGE_ON_TRANSLATION")) {
			retval|=SQL_SR_USAGE_ON_TRANSLATION;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_RowValueConstructor(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*rvc=
		conn->con->getDatabaseFeature(
		"row_value_constructor_expressions");
	if (!rvc) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(rvc,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(
				f,"VALUE_EXPRESSION")) {
			retval|=SQL_SRVC_VALUE_EXPRESSION;
		} else if (!charstring::compare(f,"NULL")) {
			retval|=SQL_SRVC_NULL;
		} else if (!charstring::compare(f,"DEFAULT")) {
			retval|=SQL_SRVC_DEFAULT;
		} else if (!charstring::compare(
				f,"ROW_SUBQUERY")) {
			retval|=SQL_SRVC_ROW_SUBQUERY;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_Sql92StringFunctions(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*sf=
		conn->con->getDatabaseFeature("string_functions");
	if (!sf) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(sf,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compareIgnoringCase(f,"CONVERT")) {
			retval|=SQL_SSF_CONVERT;
		} else if (!charstring::compareIgnoringCase(f,"LCASE") ||
				!charstring::compareIgnoringCase(f,"LOWER")) {
			retval|=SQL_SSF_LOWER;
		} else if (!charstring::compareIgnoringCase(f,"UCASE") ||
				!charstring::compareIgnoringCase(f,"UPPER")) {
			retval|=SQL_SSF_UPPER;
		} else if (!charstring::compareIgnoringCase(f,"SUBSTR") ||
				!charstring::compareIgnoringCase(f,"SUBSTRING")) {
			retval|=SQL_SSF_SUBSTRING;
		} else if (!charstring::compareIgnoringCase(f,"TRANSLATE")) {
			retval|=SQL_SSF_TRANSLATE;
		} else if (!charstring::compareIgnoringCase(f,"TRIM") ||
				!charstring::compareIgnoringCase(f,"TRIM BOTH") ||
				!charstring::compareIgnoringCase(f,"TRIM_BOTH")) {
			retval|=SQL_SSF_TRIM_BOTH;
		} else if (!charstring::compareIgnoringCase(f,"TRIM LEADING") ||
				!charstring::compareIgnoringCase(f,"TRIM_LEADING")) {
			retval|=SQL_SSF_TRIM_LEADING;
		} else if (!charstring::compareIgnoringCase(f,"TRIM TRAILING") ||
				!charstring::compareIgnoringCase(f,"TRIM_TRAILING")) {
			retval|=SQL_SSF_TRIM_TRAILING;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_ValueExpressions(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*ve=
		conn->con->getDatabaseFeature(
			"value_expressions");
	if (!ve) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(ve,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"CASE")) {
			retval|=SQL_SVE_CASE;
		} else if (!charstring::compare(f,"CAST")) {
			retval|=SQL_SVE_CAST;
		} else if (!charstring::compare(f,"COALESCE")) {
			retval|=SQL_SVE_COALESCE;
		} else if (!charstring::compare(f,"NULLIF")) {
			retval|=SQL_SVE_NULLIF;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_StaticCursorAttributes1(CONN *conn) {

	SQLUINTEGER	retval=0;

	// get what the backend supports
	const char	*sca=
		conn->con->getDatabaseFeature(
				"static_cursor_attributes");
	if (!sca) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(sca,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"NEXT")) {
			retval|=SQL_CA1_NEXT;
		} else if (!charstring::compare(f,"ABSOLUTE")) {
			retval|=SQL_CA1_ABSOLUTE;
		} else if (!charstring::compare(f,"RELATIVE")) {
			retval|=SQL_CA1_RELATIVE;
		} else if (!charstring::compare(f,"BOOKMARK")) {
			retval|=SQL_CA1_BOOKMARK;
		} else if (!charstring::compare(f,"LOCK_NO_CHANGE")) {
			retval|=SQL_CA1_LOCK_NO_CHANGE;
		} else if (!charstring::compare(f,"LOCK_EXCLUSIVE")) {
			retval|=SQL_CA1_LOCK_EXCLUSIVE;
		} else if (!charstring::compare(f,"LOCK_UNLOCK")) {
			retval|=SQL_CA1_LOCK_UNLOCK;
		} else if (!charstring::compare(f,"POS_POSITION")) {
			retval|=SQL_CA1_POS_POSITION;
		} else if (!charstring::compare(f,"POS_UPDATE")) {
			retval|=SQL_CA1_POS_UPDATE;
		} else if (!charstring::compare(f,"POS_DELETE")) {
			retval|=SQL_CA1_POS_DELETE;
		} else if (!charstring::compare(f,"POS_REFRESH")) {
			retval|=SQL_CA1_POS_REFRESH;
		} else if (!charstring::compare(f,"POSITIONED_UPDATE")) {
			retval|=SQL_CA1_POSITIONED_UPDATE;
		} else if (!charstring::compare(f,"POSITIONED_DELETE")) {
			retval|=SQL_CA1_POSITIONED_DELETE;
		} else if (!charstring::compare(f,"SELECT_FOR_UPDATE")) {
			retval|=SQL_CA1_SELECT_FOR_UPDATE;
		} else if (!charstring::compare(f,"BULK_ADD")) {
			retval|=SQL_CA1_BULK_ADD;
		} else if (!charstring::compare(
					f,"BULK_UPDATE_BY_BOOKMARK")) {
			retval|=SQL_CA1_BULK_UPDATE_BY_BOOKMARK;
		} else if (!charstring::compare(
					f,"BULK_DELETE_BY_BOOKMARK")) {
			retval|=SQL_CA1_BULK_DELETE_BY_BOOKMARK;
		} else if (!charstring::compare(
					f,"BULK_FETCH_BY_BOOKMARK")) {
			retval|=SQL_CA1_BULK_FETCH_BY_BOOKMARK;
		}
		delete[] parts[i];
	}
	delete[] parts;

	// FIXME: keep only what sqlrelay currently supports

	return retval;
}

static SQLUINTEGER SQLR_StaticCursorAttributes2(CONN *conn) {

	SQLUINTEGER	retval=0;

	// get what the backend supports
	const char	*sca=
		conn->con->getDatabaseFeature(
				"static_cursor_attributes");
	if (!sca) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(sca,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"READ_ONLY_CONCURRENCY")) {
			retval|=SQL_CA2_READ_ONLY_CONCURRENCY;
		} else if (!charstring::compare(f,"LOCK_CONCURRENCY")) {
			retval|=SQL_CA2_LOCK_CONCURRENCY;
		} else if (!charstring::compare(
					f,"OPT_ROWVER_CONCURRENCY")) {
			retval|=SQL_CA2_OPT_ROWVER_CONCURRENCY;
		} else if (!charstring::compare(
					f,"OPT_VALUES_CONCURRENCY")) {
			retval|=SQL_CA2_OPT_VALUES_CONCURRENCY;
		} else if (!charstring::compare(
					f,"SENSITIVITY_ADDITIONS")) {
			retval|=SQL_CA2_SENSITIVITY_ADDITIONS;
		} else if (!charstring::compare(
					f,"SENSITIVITY_DELETIONS")) {
			retval|=SQL_CA2_SENSITIVITY_DELETIONS;
		} else if (!charstring::compare(
					f,"SENSITIVITY_UPDATES")) {
			retval|=SQL_CA2_SENSITIVITY_UPDATES;
		} else if (!charstring::compare(f,"MAX_ROWS_SELECT")) {
			retval|=SQL_CA2_MAX_ROWS_SELECT;
		} else if (!charstring::compare(f,"MAX_ROWS_INSERT")) {
			retval|=SQL_CA2_MAX_ROWS_INSERT;
		} else if (!charstring::compare(f,"MAX_ROWS_DELETE")) {
			retval|=SQL_CA2_MAX_ROWS_DELETE;
		} else if (!charstring::compare(f,"MAX_ROWS_UPDATE")) {
			retval|=SQL_CA2_MAX_ROWS_UPDATE;
		} else if (!charstring::compare(f,"MAX_ROWS_CATALOG")) {
			retval|=SQL_CA2_MAX_ROWS_CATALOG;
		} else if (!charstring::compare(f,"CRC_EXACT")) {
			retval|=SQL_CA2_CRC_EXACT;
		} else if (!charstring::compare(f,"CRC_APPROXIMATE")) {
			retval|=SQL_CA2_CRC_APPROXIMATE;
		} else if (!charstring::compare(
					f,"SIMULATE_NON_UNIQUE")) {
			retval|=SQL_CA2_SIMULATE_NON_UNIQUE;
		} else if (!charstring::compare(
					f,"SIMULATE_TRY_UNIQUE")) {
			retval|=SQL_CA2_SIMULATE_TRY_UNIQUE;
		} else if (!charstring::compare(f,"SIMULATE_UNIQUE")) {
			retval|=SQL_CA2_SIMULATE_UNIQUE;
		}
		delete[] parts[i];
	}
	delete[] parts;

	// FIXME: keep only what sqlrelay currently supports

	return retval;
}

static SQLUINTEGER SQLR_AggregateFunctions(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*af=
		conn->con->getDatabaseFeature("aggregate_functions");
	if (!af) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(af,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"ALL")) {
			retval|=SQL_AF_ALL;
		} else if (!charstring::compare(f,"AVG")) {
			retval|=SQL_AF_AVG;
		} else if (!charstring::compare(f,"COUNT")) {
			retval|=SQL_AF_COUNT;
		} else if (!charstring::compare(f,"DISTINCT")) {
			retval|=SQL_AF_DISTINCT;
		} else if (!charstring::compare(f,"MAX")) {
			retval|=SQL_AF_MAX;
		} else if (!charstring::compare(f,"MIN")) {
			retval|=SQL_AF_MIN;
		} else if (!charstring::compare(f,"SUM")) {
			retval|=SQL_AF_SUM;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_DdlIndex(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*di=
		conn->con->getDatabaseFeature("ddl_index_operations");
	if (!di) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(di,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"CREATE_INDEX")) {
			retval|=SQL_DI_CREATE_INDEX;
		} else if (!charstring::compare(
					f,"DROP_INDEX")) {
			retval|=SQL_DI_DROP_INDEX;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static SQLUINTEGER SQLR_InsertStatement(CONN *conn) {

	SQLUINTEGER	retval=0;

	const char	*is=
		conn->con->getDatabaseFeature("insert_operations");
	if (!is) {
		return retval;
	}

	char		**parts;
	uint64_t	partcount;
	charstring::split(is,",",true,&parts,&partcount);

	for (uint64_t i=0; i<partcount; i++) {
		charstring::strip(parts[i],' ');
		const char	*f=parts[i];
		if (!charstring::compare(f,"INSERT_LITERALS")) {
			retval|=SQL_IS_INSERT_LITERALS;
		} else if (!charstring::compare(
					f,"INSERT_SEARCHED")) {
			retval|=SQL_IS_INSERT_SEARCHED;
		} else if (!charstring::compare(
					f,"SELECT_INTO")) {
			retval|=SQL_IS_SELECT_INTO;
		}
		delete[] parts[i];
	}
	delete[] parts;

	return retval;
}

static bool SQLR_InfoTypeNeedsConn(SQLUSMALLINT infotype) {
	switch (infotype) {
		case SQL_DATA_SOURCE_READ_ONLY:
		case SQL_GETDATA_EXTENSIONS:
		case SQL_DRIVER_NAME:
		case SQL_ODBC_API_CONFORMANCE:
		case SQL_ROW_UPDATES:
		case SQL_ODBC_SAG_CLI_CONFORMANCE:
		case SQL_CONVERT_BIGINT:
		case SQL_CONVERT_BINARY:
		case SQL_CONVERT_BIT:
		case SQL_CONVERT_CHAR:
		case SQL_CONVERT_DATE:
		case SQL_CONVERT_DECIMAL:
		case SQL_CONVERT_DOUBLE:
		case SQL_CONVERT_FLOAT:
		case SQL_CONVERT_INTEGER:
		case SQL_CONVERT_LONGVARCHAR:
		case SQL_CONVERT_NUMERIC:
		case SQL_CONVERT_REAL:
		case SQL_CONVERT_SMALLINT:
		case SQL_CONVERT_TIME:
		case SQL_CONVERT_TIMESTAMP:
		case SQL_CONVERT_TINYINT:
		case SQL_CONVERT_VARBINARY:
		case SQL_CONVERT_VARCHAR:
		case SQL_CONVERT_LONGVARBINARY:
		case SQL_DRIVER_ODBC_VER:
		case SQL_POS_OPERATIONS:
		case SQL_BOOKMARK_PERSISTENCE:
		#if (ODBCVER >= 0x0300)
		case SQL_XOPEN_CLI_YEAR:
		case SQL_ACTIVE_ENVIRONMENTS:
		case SQL_ASYNC_MODE:
		case SQL_CONVERT_WCHAR:
		case SQL_CONVERT_INTERVAL_DAY_TIME:
		case SQL_CONVERT_INTERVAL_YEAR_MONTH:
		case SQL_CONVERT_WLONGVARCHAR:
		case SQL_CONVERT_WVARCHAR:
		case SQL_DYNAMIC_CURSOR_ATTRIBUTES1:
		case SQL_DYNAMIC_CURSOR_ATTRIBUTES2:
		case SQL_KEYSET_CURSOR_ATTRIBUTES1:
		case SQL_KEYSET_CURSOR_ATTRIBUTES2:
		case SQL_MAX_ASYNC_CONCURRENT_STATEMENTS:
		case SQL_ODBC_INTERFACE_CONFORMANCE:
		case SQL_PARAM_ARRAY_ROW_COUNTS:
		case SQL_PARAM_ARRAY_SELECTS:
		case SQL_STANDARD_CLI_CONFORMANCE:
		case SQL_DM_VER:
		#if (ODBCVER >= 0x0380)
		case SQL_ASYNC_DBC_FUNCTIONS:
		#endif
		#endif
		#ifdef SQL_DRIVER_AWARE_POOLING_SUPPORTED
		case SQL_DRIVER_AWARE_POOLING_SUPPORTED:
		#endif
		#ifdef SQL_ASYNC_NOTIFICATION
		case SQL_ASYNC_NOTIFICATION:
		#endif
			return false;
		default:
			return true;
	}
}

SQLRETURN SQL_API SQLGetInfo(SQLHDBC connectionhandle,
					SQLUSMALLINT infotype,
					SQLPOINTER infovalue,
					SQLSMALLINT bufferlength,
					SQLSMALLINT *stringlength) {
	debugFunction();

	// a null connection handle is invalid unless the requested info
	// type can be answered without a live connection
	CONN	*conn=(CONN *)connectionhandle;
	if ((connectionhandle==SQL_NULL_HANDLE || !conn || !conn->con) &&
			SQLR_InfoTypeNeedsConn(infotype)) {
		if (!conn) {
			debugPrintf("  NULL conn handle\n");
		} else {
			debugPrintf("  NULL conn->con handle\n");
		}
		return SQL_INVALID_HANDLE;
	}

	// bail if bufferlength < 0
	if (bufferlength<0) {
		debugPrintf("  bufferlength < 0 (%lld)\n",
						(int64_t)bufferlength);
		// conn can legitimately be NULL here, for info
		// types that don't require a live connection
		if (conn) {
			SQLR_CONNSetError(conn,
				"Invalid string or buffer length",0,"HY090");
		}
		return SQL_ERROR;
	}

	union {
		const char	*strval;
		SQLUINTEGER	uintval;
		SQLUSMALLINT	usmallintval;
	} val;
	int16_t	type=-1;

	switch (infotype) {
		case SQL_ACTIVE_CONNECTIONS:
			// aka SQL_MAX_DRIVER_CONNECTIONS
			// aka SQL_MAXIMUM_DRIVER_CONNECTIONS
			debugPrintf("  infotype: "
					"SQL_ACTIVE_CONNECTIONS/"
					"SQL_MAX_DRIVER_CONNECTIONS/"
					"SQL_MAXIMUM_DRIVER_CONNECTIONS\n");
			val.usmallintval=
				(SQLUSMALLINT)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
							"max_connections"));
			type=2;
			break;
		case SQL_ACTIVE_STATEMENTS:
			// aka SQL_MAX_CONCURRENT_ACTIVITIES
			// aka SQL_MAXIMUM_CONCURRENT_ACTIVITIES
			debugPrintf("  infotype: "
					"SQL_ACTIVE_STATEMENTS/"
					"SQL_MAX_CONCURRENT_ACTIVITIES/"
					"SQL_MAXIMUM_CONCURRENT_ACTIVITIES\n");
			val.usmallintval=
				(SQLUSMALLINT)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
							"max_statements"));
			type=2;
			break;
		case SQL_DATA_SOURCE_NAME:
			debugPrintf("  infotype: "
					"SQL_DATA_SOURCE_NAME\n");
			val.strval=conn->dsn;
			type=0;
			break;
		case SQL_FETCH_DIRECTION:
			debugPrintf("  infotype: "
					"SQL_FETCH_DIRECTION\n");
			val.uintval=SQLR_FetchDirection(conn);
			type=1;
			break;
		case SQL_SERVER_NAME:
			debugPrintf("  infotype: "
					"SQL_SERVER_NAME\n");
			val.strval=conn->server;
			type=0;
			break;
		case SQL_SEARCH_PATTERN_ESCAPE:
			debugPrintf("  infotype: "
					"SQL_SEARCH_PATTERN_ESCAPE\n");
			val.strval=conn->con->getDatabaseFeature(
					"search_string_escape");
			type=0;
			break;
		case SQL_DATABASE_NAME:
			debugPrintf("  infotype: "
					"SQL_DATABASE_NAME\n");
			val.strval=conn->con->getCurrentDatabase();
			type=0;
			break;
		case SQL_DBMS_NAME:
			debugPrintf("  infotype: "
					"SQL_DBMS_NAME\n");
			val.strval=conn->con->identify();
			type=0;
			break;
		case SQL_DBMS_VER:
			debugPrintf("  infotype: "
					"SQL_DBMS_VER\n");
			val.strval=conn->con->dbVersion();
			type=0;
			break;
		case SQL_ACCESSIBLE_TABLES:
			debugPrintf("  infotype: "
					"SQL_ACCESSIBLE_TABLES\n");
			val.strval=sqlrconnection::isYes(
				conn->con->getDatabaseFeature(
						"all_tables_are_selectable"))?
							"Y":"N";
			type=0;
			break;
		case SQL_ACCESSIBLE_PROCEDURES:
			debugPrintf("  infotype: "
					"SQL_ACCESSIBLE_PROCEDURES\n");
			val.strval=sqlrconnection::isYes(
				conn->con->getDatabaseFeature(
						"all_procedures_are_callable"))?
							"Y":"N";
			type=0;
			break;
		case SQL_CURSOR_COMMIT_BEHAVIOR:
			debugPrintf("  infotype: "
					"SQL_CURSOR_COMMIT_BEHAVIOR\n");
			val.usmallintval=
				SQLR_FeatureContains(conn,
				"open_cursors_across","COMMIT")?
					SQL_CB_PRESERVE:SQL_CB_CLOSE;
			type=2;
			break;
		case SQL_DATA_SOURCE_READ_ONLY:
			debugPrintf("  infotype: "
					"SQL_DATA_SOURCE_READ_ONLY\n");
			val.strval="N";
			type=0;
			break;
		case SQL_DEFAULT_TXN_ISOLATION:
			{
			debugPrintf("  infotype: "
					"SQL_DEFAULT_TXN_ISOLATION\n");
			const char	*dilstr=
				conn->con->getDefaultIsolationLevel(
				SQLRCLIENTISOLATIONLEVELFORMAT_ODBC);
			if (!charstring::compare(dilstr,
						"SQL_TXN_SERIALIZABLE")) {
				val.uintval=SQL_TXN_SERIALIZABLE;
			} else if (!charstring::compare(dilstr,
						"SQL_TXN_REPEATABLE_READ")) {
				val.uintval=SQL_TXN_REPEATABLE_READ;
			} else if (!charstring::compare(dilstr,
						"SQL_TXN_READ_UNCOMMITTED")) {
				val.uintval=SQL_TXN_READ_UNCOMMITTED;
			} else {
				val.uintval=SQL_TXN_READ_COMMITTED;
			}
			type=1;
			}
			break;
		case SQL_IDENTIFIER_CASE:
			debugPrintf("  infotype: "
					"SQL_IDENTIFIER_CASE\n");
			val.usmallintval=SQLR_IdentifierCase(conn);
			type=2;
			break;
		case SQL_IDENTIFIER_QUOTE_CHAR:
			debugPrintf("  infotype: "
					"SQL_IDENTIFIER_QUOTE_CHAR\n");
			val.strval=(char *)
				conn->con->getDatabaseFeature(
					"identifier_quote_string");
			type=0;
			break;
		case SQL_MAX_COLUMN_NAME_LEN:
			// aka SQL_MAXIMUM_COLUMN_NAME_LENGTH
			debugPrintf("  infotype: "
					"SQL_MAX_COLUMN_NAME_LEN/"
					"SQL_MAXIMUM_COLUMN_NAME_LEN\n");
			val.usmallintval=
				(SQLUSMALLINT)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
						"max_column_name_length"));
			type=2;
			break;
		case SQL_MAX_CURSOR_NAME_LEN:
			// aka SQL_MAXIMUM_CURSOR_NAME_LENGTH
			debugPrintf("  infotype: "
					"SQL_MAX_CURSOR_NAME_LEN/"
					"SQL_MAXIMUM_CURSOR_NAME_LEN\n");
			val.usmallintval=
				(SQLUSMALLINT)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
						"max_cursor_name_length"));
			type=2;
			break;
		case SQL_MAX_OWNER_NAME_LEN:
			// aka SQL_MAX_SCHEMA_NAME_LEN
			// aka SQL_MAXIMUM_SCHEMA_NAME_LENGTH
			debugPrintf("  infotype: "
					"SQL_MAX_OWNER_NAME_LEN/"
					"SQL_MAX_SCHEMA_NAME_LEN/"
					"SQL_MAXIMUM_SCHEMA_NAME_LEN\n");
			val.usmallintval=
				(SQLUSMALLINT)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
						"max_schema_name_length"));
			// 0 means no max or unknown, which may be the case.
			// But, returning 0 causes some apps (Delphi):
			// * not to call SQLGetInfo(SQL_USER_NAME)
			// * thus not to recognize the schema name returned by
			// 	SQLTables as the schema
			// * thus to build and quote table names like "dbo.tbl"
			// 	rather than "dbo"."tbl", which fails.
			// Hilariously, Delphi doesn't actually use this value
			// to size the schema-name buffer.  It just doesn't
			// call SQLGetInfo(SQL_USER_NAME) if it returns 0.
			// So, if we get 0 for this, then we'll fall back to
			// 128 which causes some apps to be more well behaved.
			if (!val.usmallintval) {
				val.usmallintval=128;
			}
			type=2;
			break;
		case SQL_MAX_CATALOG_NAME_LEN:
			// aka SQL_MAXIMUM_CATALOG_NAME_LENGTH
			debugPrintf("  infotype: "
					"SQL_MAX_CATALOG_NAME_LEN\n");
			val.usmallintval=
				(SQLUSMALLINT)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
						"max_catalog_name_length"));
			type=2;
			break;
		case SQL_MAX_TABLE_NAME_LEN:
			debugPrintf("  infotype: "
					"SQL_MAX_TABLE_NAME_LEN\n");
			val.usmallintval=
				(SQLUSMALLINT)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
						"max_table_name_length"));
			type=2;
			break;
		case SQL_SCROLL_CONCURRENCY:
			debugPrintf("  infotype: "
					"SQL_SCROLL_CONCURRENCY\n");
			val.uintval=SQLR_ScrollConcurrency(conn);
			type=1;
			break;
		case SQL_TXN_CAPABLE:
			// aka SQL_TRANSACTION_CAPABLE
			debugPrintf("  infotype: "
					"SQL_TXN_CAPABLE\n");
			val.usmallintval=SQLR_TxnCapable(conn);
			type=2;
			break;
		case SQL_USER_NAME:
			debugPrintf("  infotype: "
					"SQL_USER_NAME\n");
			val.strval=conn->con->getCurrentUser();
			type=0;
			break;
		case SQL_TXN_ISOLATION_OPTION:
			// aka SQL_TRANSACTION_ISOLATION_OPTION
			debugPrintf("  infotype: "
					"SQL_TXN_ISOLATION_OPTION/"
					"SQL_TRANSACTION_ISOLATION_OPTION\n");
			val.uintval=SQLR_TxnIsolationOption(conn);
			type=1;
			break;
		case SQL_INTEGRITY:
			// aka SQL_ODBC_SQL_OPT_IEF
			debugPrintf("  infotype: "
					"SQL_INTEGRITY/"
					"SQL_ODBC_SQL_OPT_IEF\n");
			val.strval=sqlrconnection::isYes(
				conn->con->getDatabaseFeature(
				"supports_integrity_enhancement_facility"))?
							"Y":"N";
			type=0;
			break;
		case SQL_GETDATA_EXTENSIONS:
			debugPrintf("  infotype: "
					"SQL_GETDATA_EXTENSIONS\n");
			val.uintval=SQL_GD_ANY_COLUMN|SQL_GD_ANY_ORDER|
						SQL_GD_BOUND|SQL_GD_BLOCK;
			type=1;
			break;
		case SQL_NULL_COLLATION:
			debugPrintf("  infotype: "
					"SQL_NULL_COLLATION\n");
			val.usmallintval=SQLR_NullCollation(conn);
			type=2;
			break;
		case SQL_ALTER_TABLE:
			debugPrintf("  infotype: "
					"SQL_ALTER_TABLE\n");
			val.uintval=SQLR_AlterTable(conn);
			type=1;
			break;
		case SQL_ORDER_BY_COLUMNS_IN_SELECT:
			debugPrintf("  infotype: "
					"SQL_ORDER_BY_COLUMNS_IN_SELECT\n");
			val.strval=sqlrconnection::isYes(
				conn->con->getDatabaseFeature(
				"supports_order_by_unrelated"))?
							"N":"Y";
			type=0;
			break;
		case SQL_SPECIAL_CHARACTERS:
			debugPrintf("  infotype: "
					"SQL_SPECIAL_CHARACTERS\n");
			val.strval=conn->con->getDatabaseFeature(
						"extra_name_characters");
			type=0;
			break;
		case SQL_MAX_COLUMNS_IN_GROUP_BY:
			// aka SQL_MAXIMUM_COLUMNS_IN_GROUP_BY
			debugPrintf("  infotype: "
					"SQL_MAX_COLUMNS_IN_GROUP_BY/"
					"SQL_MAXIMUM_COLUMNS_IN_GROUP_BY\n");
			val.usmallintval=
				(SQLUSMALLINT)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
						"max_columns_in_group_by"));
			type=2;
			break;
		case SQL_MAX_COLUMNS_IN_INDEX:
			// aka SQL_MAXIMUM_COLUMNS_IN_INDEX
			debugPrintf("  infotype: "
					"SQL_MAX_COLUMNS_IN_INDEX/"
					"SQL_MAXIMUM_COLUMNS_IN_INDEX\n");
			val.usmallintval=
				(SQLUSMALLINT)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
						"max_columns_in_index"));
			type=2;
			break;
		case SQL_MAX_COLUMNS_IN_ORDER_BY:
			// aka SQL_MAXIMUM_COLUMNS_IN_ORDER_BY
			debugPrintf("  infotype: "
					"SQL_MAX_COLUMNS_IN_ORDER_BY/"
					"SQL_MAXIMUM_COLUMNS_IN_ORDER_BY\n");
			val.usmallintval=
				(SQLUSMALLINT)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
						"max_columns_in_order_by"));
			type=2;
			break;
		case SQL_MAX_COLUMNS_IN_SELECT:
			// aka SQL_MAXIMUM_COLUMNS_IN_SELECT
			debugPrintf("  infotype: "
					"SQL_MAX_COLUMNS_IN_SELECT/"
					"SQL_MAXIMUM_COLUMNS_IN_SELECT\n");
			val.usmallintval=
				(SQLUSMALLINT)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
						"max_columns_in_select"));
			type=2;
			break;
		case SQL_MAX_COLUMNS_IN_TABLE:
			debugPrintf("  infotype: "
					"SQL_MAX_COLUMNS_IN_TABLE\n");
			val.usmallintval=
				(SQLUSMALLINT)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
						"max_columns_in_table"));
			type=2;
			break;
		case SQL_MAX_INDEX_SIZE:
			// aka SQL_MAXIMUM_INDEX_SIZE
			debugPrintf("  infotype: "
					"SQL_MAX_INDEX_SIZE/"
					"SQL_MAXIMUM_INDEX_SIZE\n");
			val.uintval=
				(SQLUINTEGER)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
							"max_index_length"));
			type=1;
			break;
		case SQL_MAX_ROW_SIZE:
			// aka SQL_MAXIMUM_ROW_SIZE
			debugPrintf("  infotype: "
					"SQL_MAX_ROW_SIZE/"
					"SQL_MAXIMUM_ROW_SIZE\n");
			val.uintval=
				(SQLUINTEGER)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
							"max_row_size"));
			type=1;
			break;
		case SQL_MAX_STATEMENT_LEN:
			// aka SQL_MAXIMUM_STATEMENT_LENGTH
			debugPrintf("  infotype: "
					"SQL_MAX_STATEMENT_LEN/"
					"SQL_MAXIMUM_STATEMENT_LENGTH\n");
			val.uintval=
				(SQLUINTEGER)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
						"max_statement_length"));
			type=1;
			break;
		case SQL_MAX_TABLES_IN_SELECT:
			// aka SQL_MAXIMUM_TABLES_IN_SELECT
			debugPrintf("  infotype: "
					"SQL_MAX_TABLES_IN_SELECT/"
					"SQL_MAXIMUM_TABLES_IN_SELECT\n");
			val.usmallintval=
				(SQLUSMALLINT)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
						"max_tables_in_select"));
			type=2;
			break;
		case SQL_MAX_USER_NAME_LEN:
			// aka SQL_MAXIMUM_USER_NAME_LENGTH
			debugPrintf("  infotype: "
					"SQL_MAX_USER_NAME_LEN/"
					"SQL_MAXIMUM_USER_NAME_LENGTH\n");
			val.usmallintval=
				(SQLUSMALLINT)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
						"max_user_name_length"));
			type=2;
			break;
		#if (ODBCVER >= 0x0300)
		case SQL_OJ_CAPABILITIES:
			// aka SQL_OUTER_JOIN_CAPABILITIES
			debugPrintf("  infotype: "
					"SQL_OJ_CAPABILITIES/"
					"SQL_OUTER_JOIN_CAPABILITIES\n");
			val.uintval=SQLR_OjCapabilities(conn);
			type=1;
			break;
		case SQL_XOPEN_CLI_YEAR:
			debugPrintf("  infotype: "
					"SQL_XOPEN_CLI_YEAR\n");
			val.strval="1996";
			type=0;
			break;
		case SQL_CURSOR_SENSITIVITY:
			debugPrintf("  infotype: "
					"SQL_CURSOR_SENSITIVITY\n");
			val.uintval=SQLR_CursorSensitivity(conn);
			type=1;
			break;
		case SQL_DESCRIBE_PARAMETER:
			debugPrintf("  infotype: "
					"SQL_DESCRIBE_PARAMETER\n");
			val.strval=sqlrconnection::isYes(
				conn->con->getDatabaseFeature(
				"supports_describe_parameter"))?
							"Y":"N";
			type=0;
			break;
		case SQL_CATALOG_NAME:
			debugPrintf("  infotype: "
					"SQL_CATALOG_NAME\n");
			val.strval=charstring::isNullOrEmpty(
					conn->con->getDatabaseFeature(
						"catalog_term"))?"N":"Y";
			type=0;
			break;
		case SQL_COLLATION_SEQ:
			debugPrintf("  infotype: "
					"SQL_COLLATION_SEQ\n");
			val.strval=conn->con->
					getDatabaseFeature(
						"collation_seq");
			type=0;
			break;
		case SQL_MAX_IDENTIFIER_LEN:
			// aka SQL_MAXIMUM_IDENTIFIER_LENGTH
			debugPrintf("  infotype: "
					"SQL_MAX_IDENTIFIER_LEN/"
					"SQL_MAXIMUM_IDENTIFIER_LENGTH\n");
			val.usmallintval=(SQLUSMALLINT)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
						"max_identifier_length"));
			type=2;
			break;
		#endif
		case SQL_DRIVER_HDBC:
			debugPrintf("  unsupported infotype: "
						"SQL_DRIVER_HDBC\n");
			SQLR_ConnSetOptionalFeatureNotImplementedError(conn);
			return SQL_ERROR;
		case SQL_DRIVER_HENV:
			debugPrintf("  unsupported infotype: "
						"SQL_DRIVER_HENV\n");
			SQLR_ConnSetOptionalFeatureNotImplementedError(conn);
			return SQL_ERROR;
		case SQL_DRIVER_HSTMT:
			debugPrintf("  unsupported infotype: "
						"SQL_DRIVER_HSTMT\n");
			SQLR_ConnSetOptionalFeatureNotImplementedError(conn);
			return SQL_ERROR;
		case SQL_DRIVER_NAME:
			debugPrintf("  infotype: "
					"SQL_DRIVER_NAME\n");
			#ifdef _WIN32
			val.strval="libsqlrodbc.dll";
			#else
			val.strval="libsqlrodbc.so";
			#endif
			type=0;
			break;
		case SQL_DRIVER_VER:
			debugPrintf("  infotype: "
					"SQL_DRIVER_VER\n");
			val.strval=conn->con->clientVersion();
			type=0;
			break;
		case SQL_ODBC_API_CONFORMANCE:
			debugPrintf("  infotype: "
					"SQL_ODBC_API_CONFORMANCE\n");
			val.usmallintval=SQL_OAC_LEVEL2;
			type=2;
			break;
		case SQL_ODBC_VER:
			debugPrintf("  infotype: "
					"SQL_ODBC_VER\n");
			// FIXME: this should be of format ##.##.####
			// (major.minor.release)
			// Though, I think the driver manager always
			// intercepts this and returns its version.
			val.strval=conn->con->clientVersion();
			type=0;
			break;
		case SQL_ROW_UPDATES:
			debugPrintf("  infotype: "
					"SQL_ROW_UPDATES\n");
			// this driver doesn't support row updates
			val.strval="N";
			type=0;
			break;
		case SQL_ODBC_SAG_CLI_CONFORMANCE:
			debugPrintf("  infotype: "
					"SQL_ODBC_SAG_CLI_CONFORMANCE\n");
			// conservative guess
			val.usmallintval=SQL_OSCC_NOT_COMPLIANT;
			type=2;
			break;
		case SQL_ODBC_SQL_CONFORMANCE:
			debugPrintf("  infotype: "
					"SQL_ODBC_SQL_CONFORMANCE\n");
			val.usmallintval=SQLR_OdbcSqlConformance(conn);
			type=2;
			break;
		case SQL_PROCEDURES:
			debugPrintf("  infotype: "
					"SQL_PROCEDURES\n");
			val.strval=SQLR_FeatureContains(conn,
				"stored_programs","PROCEDURES")?
							"Y":"N";
			type=0;
			break;
		case SQL_CONCAT_NULL_BEHAVIOR:
			debugPrintf("  infotype: "
					"SQL_CONCAT_NULL_BEHAVIOR\n");
			val.usmallintval=SQLR_ConcatNullBehavior(conn);
			type=2;
			break;
		case SQL_CURSOR_ROLLBACK_BEHAVIOR:
			debugPrintf("  infotype: "
					"SQL_CURSOR_ROLLBACK_BEHAVIOR\n");
			val.usmallintval=
				SQLR_FeatureContains(conn,
				"open_cursors_across","ROLLBACK")?
					SQL_CB_PRESERVE:SQL_CB_CLOSE;
			type=2;
			break;
		case SQL_EXPRESSIONS_IN_ORDERBY:
			debugPrintf("  infotype: "
					"SQL_EXPRESSIONS_IN_ORDERBY\n");
			val.strval=sqlrconnection::isYes(
				conn->con->getDatabaseFeature(
					"supports_expressions_in_order_by"))?
							"Y":"N";
			type=0;
			break;
		case SQL_MAX_PROCEDURE_NAME_LEN:
			debugPrintf("  infotype: "
					"SQL_MAX_PROCEDURE_NAME_LEN\n");
			val.usmallintval=
				(SQLUSMALLINT)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
						"max_procedure_name_length"));
			type=2;
			break;
		case SQL_MULT_RESULT_SETS:
			debugPrintf("  infotype: "
					"SQL_MULT_RESULT_SETS\n");
			val.strval=sqlrconnection::isYes(
				conn->con->getDatabaseFeature(
					"supports_multiple_result_sets"))?
							"Y":"N";
			type=0;
			break;
		case SQL_MULTIPLE_ACTIVE_TXN:
			debugPrintf("  infotype: "
					"SQL_MULTIPLE_ACTIVE_TXN\n");
			val.strval=sqlrconnection::isYes(
				conn->con->getDatabaseFeature(
					"supports_multiple_transactions"))?
							"Y":"N";
			type=0;
			break;
		case SQL_OUTER_JOINS:
			debugPrintf("  infotype: "
					"SQL_OUTER_JOINS\n");
			val.strval=SQLR_FeatureContains(conn,
					"outer_joins","BASIC")?
							"Y":"N";
			type=0;
			break;
		case SQL_OWNER_TERM:
			// aka SQL_SCHEMA_TERM
			debugPrintf("  infotype: "
					"SQL_OWNER_TERM/"
					"SQL_SCHEMA_TERM\n");
			val.strval=conn->con->getDatabaseFeature(
							"schema_term");
			type=0;
			break;
		case SQL_PROCEDURE_TERM:
			debugPrintf("  infotype: "
					"SQL_PROCEDURE_TERM\n");
			val.strval=conn->con->getDatabaseFeature(
						"procedure_term");
			type=0;
			break;
		case SQL_QUALIFIER_NAME_SEPARATOR:
			// aka SQL_CATALOG_NAME_SEPARATOR
			debugPrintf("  infotype: "
					"SQL_QUALIFIER_NAME_SEPARATOR/"
					"SQL_CATALOG_NAME_SEPARATOR\n");
			val.strval=conn->con->getDatabaseFeature(
						"catalog_separator");
			type=0;
			break;
		case SQL_QUALIFIER_TERM:
			// aka SQL_CATALOG_TERM
			debugPrintf("  infotype: "
					"SQL_QUALIFIER_TERM/"
					"SQL_CATALOG_TERM\n");
			val.strval=conn->con->getDatabaseFeature(
							"catalog_term");
			type=0;
			break;
		case SQL_SCROLL_OPTIONS:
			debugPrintf("  infotype: "
					"SQL_SCROLL_OPTIONS\n");
			val.uintval=SQLR_ScrollOptions(conn);
			type=1;
			break;
		case SQL_TABLE_TERM:
			debugPrintf("  infotype: "
					"SQL_TABLE_TERM\n");
			val.strval=(char *)
				conn->con->getDatabaseFeature(
						"table_term");
			type=0;
			break;
		case SQL_CONVERT_FUNCTIONS:
			debugPrintf("  infotype: "
					"SQL_CONVERT_FUNCTIONS\n");
			val.uintval=SQLR_ConvertFunctions(conn);
			type=1;
			break;
		case SQL_NUMERIC_FUNCTIONS:
			debugPrintf("  infotype: "
					"SQL_NUMERIC_FUNCTIONS\n");
			val.uintval=SQLR_NumericFunctions(conn);
			type=1;
			break;
		case SQL_STRING_FUNCTIONS:
			debugPrintf("  infotype: "
					"SQL_STRING_FUNCTIONS\n");
			val.uintval=SQLR_StringFunctions(conn);
			type=1;
			break;
		case SQL_SYSTEM_FUNCTIONS:
			debugPrintf("  infotype: "
					"SQL_SYSTEM_FUNCTIONS\n");
			val.uintval=SQLR_SystemFunctions(conn);
			type=1;
			break;
		case SQL_TIMEDATE_FUNCTIONS:
			debugPrintf("  infotype: "
					"SQL_TIMEDATE_FUNCTIONS\n");
			val.uintval=SQLR_TimedateFunctions(conn);
			type=1;
			break;
		case SQL_CONVERT_BIGINT:
			debugPrintf("  infotype: "
					"SQL_CONVERT_BIGINT\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_BINARY:
			debugPrintf("  infotype: "
					"SQL_CONVERT_BINARY\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_BIT:
			debugPrintf("  infotype: "
					"SQL_CONVERT_BIT\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_CHAR:
			debugPrintf("  infotype: "
					"SQL_CONVERT_CHAR\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_DATE:
			debugPrintf("  infotype: "
					"SQL_CONVERT_DATE\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_DECIMAL:
			debugPrintf("  infotype: "
					"SQL_CONVERT_DECIMAL\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_DOUBLE:
			debugPrintf("  infotype: "
					"SQL_CONVERT_DOUBLE\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_FLOAT:
			debugPrintf("  infotype: "
					"SQL_CONVERT_FLOAT\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_INTEGER:
			debugPrintf("  infotype: "
					"SQL_CONVERT_INTEGER\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_LONGVARCHAR:
			debugPrintf("  infotype: "
					"SQL_CONVERT_LONGVARCHAR\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_NUMERIC:
			debugPrintf("  infotype: "
					"SQL_CONVERT_NUMERIC\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_REAL:
			debugPrintf("  infotype: "
					"SQL_CONVERT_REAL\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_SMALLINT:
			debugPrintf("  infotype: "
					"SQL_CONVERT_SMALLINT\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_TIME:
			debugPrintf("  infotype: "
					"SQL_CONVERT_TIME\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_TIMESTAMP:
			debugPrintf("  infotype: "
					"SQL_CONVERT_TIMESTAMP\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_TINYINT:
			debugPrintf("  infotype: "
					"SQL_CONVERT_TINYINT\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_VARBINARY:
			debugPrintf("  infotype: "
					"SQL_CONVERT_VARBINARY\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_VARCHAR:
			debugPrintf("  infotype: "
					"SQL_CONVERT_VARCHAR\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_LONGVARBINARY:
			debugPrintf("  infotype: "
					"SQL_CONVERT_LONGVARBINARY\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CORRELATION_NAME:
			debugPrintf("  infotype: "
					"SQL_CORRELATION_NAME\n");
			val.usmallintval=SQLR_CorrelationName(conn);
			type=2;
			break;
		case SQL_NON_NULLABLE_COLUMNS:
			debugPrintf("  infotype: "
					"SQL_NON_NULLABLE_COLUMNS\n");
			val.usmallintval=SQLR_NonNullableColumns(conn);
			type=2;
			break;
		case SQL_DRIVER_HLIB:
			debugPrintf("  unsupported infotype: "
					"SQL_DRIVER_HLIB\n");
			SQLR_ConnSetOptionalFeatureNotImplementedError(conn);
			return SQL_ERROR;
		case SQL_DRIVER_ODBC_VER:
			debugPrintf("  infotype: "
					"SQL_DRIVER_ODBC_VER\n");
			#if (ODBCVER == 0x0380)
				val.strval="03.80";
			#elif (ODBCVER >= 0x0300)
				val.strval="03.00";
			#else
				val.strval="02.00";
			#endif
			type=0;
			break;
		case SQL_LOCK_TYPES:
			debugPrintf("  infotype: "
					"SQL_LOCK_TYPES\n");
			val.uintval=SQLR_LockTypes(conn);
			type=1;
			break;
		case SQL_POS_OPERATIONS:
			debugPrintf("  infotype: "
					"SQL_POS_OPERATIONS\n");
			// sqlrelay only supports SQL_POS_POSITION
			val.uintval=SQL_POS_POSITION;
			type=1;
			break;
		case SQL_POSITIONED_STATEMENTS:
			debugPrintf("  infotype: "
					"SQL_POSITIONED_STATEMENTS\n");
			val.uintval=SQLR_PositionedStatements(conn);
			type=1;
			break;
		case SQL_BOOKMARK_PERSISTENCE:
			debugPrintf("  infotype: "
					"SQL_BOOKMARK_PERSISTENCE\n");
			// sqlrelay doesn't currently support bookmarks
			val.uintval=0;
			type=1;
			break;
		case SQL_STATIC_SENSITIVITY:
			debugPrintf("  infotype: "
					"SQL_STATIC_SENSITIVITY\n");
			val.uintval=SQLR_StaticSensitivity(conn);
			type=1;
			break;
		case SQL_FILE_USAGE:
			debugPrintf("  infotype: "
					"SQL_FILE_USAGE\n");
			val.usmallintval=SQLR_FileUsage(conn);
			type=2;
			break;
		case SQL_COLUMN_ALIAS:
			debugPrintf("  infotype: "
					"SQL_COLUMN_ALIAS\n");
			val.strval=sqlrconnection::isYes(
				conn->con->getDatabaseFeature(
					"supports_column_aliasing"))?
							"Y":"N";
			type=0;
			break;
		case SQL_GROUP_BY:
			debugPrintf("  infotype: "
					"SQL_GROUP_BY\n");
			val.usmallintval=SQLR_GroupBy(conn);
			type=2;
			break;
		case SQL_KEYWORDS:
			debugPrintf("  infotype: "
					"SQL_KEYWORDS\n");
			val.strval=conn->con->getDatabaseFeature(
							"sql_keywords");
			type=0;
			break;
		case SQL_OWNER_USAGE:
			// aka SQL_SCHEMA_USAGE
			debugPrintf("  infotype: "
					"SQL_OWNER_USAGE/"
					"SQL_SCHEMA_USAGE\n");
			val.uintval=SQLR_OwnerUsage(conn);
			type=1;
			break;
		case SQL_QUALIFIER_USAGE:
			// aka SQL_CATALOG_USAGE
			debugPrintf("  infotype: "
					"SQL_QUALIFIER_USAGE/"
					"SQL_CATALOG_USAGE\n");
			val.uintval=SQLR_QualifierUsage(conn);
			type=1;
			break;
		case SQL_QUOTED_IDENTIFIER_CASE:
			debugPrintf("  infotype: "
					"SQL_QUOTED_IDENTIFIER_CASE\n");
			val.usmallintval=SQLR_QuotedIdentifierCase(conn);
			type=2;
			break;
		case SQL_SUBQUERIES:
			debugPrintf("  infotype: "
					"SQL_SUBQUERIES\n");
			val.uintval=SQLR_Subqueries(conn);
			type=1;
			break;
		case SQL_UNION:
			// aka SQL_UNION_STATEMENT
			debugPrintf("  infotype: "
					"SQL_UNION/"
					"SQL_UNION_STATEMENT\n");
			val.uintval=SQLR_UnionSupport(conn);
			type=1;
			break;
		case SQL_MAX_ROW_SIZE_INCLUDES_LONG:
			debugPrintf("  infotype: "
					"SQL_MAX_ROW_SIZE_INCLUDES_LONG\n");
			val.strval=sqlrconnection::isYes(
				conn->con->getDatabaseFeature(
					"does_max_row_size_include_blobs"))?
								"Y":"N";
			type=0;
			break;
		case SQL_MAX_CHAR_LITERAL_LEN:
			debugPrintf("  infotype: "
					"SQL_MAX_CHAR_LITERAL_LEN\n");
			val.uintval=
				(SQLUINTEGER)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
						"max_char_literal_length"));
			type=1;
			break;
		case SQL_TIMEDATE_ADD_INTERVALS:
			debugPrintf("  infotype: "
					"SQL_TIMEDATE_ADD_INTERVALS\n");
			val.uintval=SQLR_TimeDateAddIntervals(conn);
			type=1;
			break;
		case SQL_TIMEDATE_DIFF_INTERVALS:
			debugPrintf("  infotype: "
					"SQL_TIMEDATE_DIFF_INTERVALS\n");
			val.uintval=SQLR_TimeDateDiffIntervals(conn);
			type=1;
			break;
		case SQL_NEED_LONG_DATA_LEN:
			debugPrintf("  infotype: "
					"SQL_NEED_LONG_DATA_LEN\n");
			val.strval=(sqlrconnection::isYes(
				conn->con->getDatabaseFeature(
						"need_long_data_length")))?
								"Y":"N";
			type=0;
			break;
		case SQL_MAX_BINARY_LITERAL_LEN:
			debugPrintf("  infotype: "
					"SQL_MAX_BINARY_LITERAL_LEN\n");
			val.uintval=
				(SQLUINTEGER)
				charstring::convertToUnsignedInteger(
					conn->con->getDatabaseFeature(
						"max_binary_literal_length"));
			type=1;
			break;
		case SQL_LIKE_ESCAPE_CLAUSE:
			debugPrintf("  infotype: "
					"SQL_LIKE_ESCAPE_CLAUSE\n");
			val.strval=sqlrconnection::isYes(
				conn->con->getDatabaseFeature(
					"supports_like_escape_clause"))?
								"Y":"N";
			type=0;
			break;
		case SQL_QUALIFIER_LOCATION:
			// aka SQL_CATALOG_LOCATION
			debugPrintf("  infotype: "
					"SQL_QUALIFIER_LOCATION/"
					"SQL_CATALOG_LOCATION\n");
			val.usmallintval=SQLR_QualifierLocation(conn);
			type=2;
			break;
		#if (ODBCVER >= 0x0300)
		case SQL_ACTIVE_ENVIRONMENTS:
			debugPrintf("  infotype: "
					"SQL_ACTIVE_ENVIRONMENTS\n");
			// no max
			val.usmallintval=0;
			type=2;
			break;
		case SQL_ALTER_DOMAIN:
			debugPrintf("  infotype: "
					"SQL_ALTER_DOMAIN\n");
			val.uintval=SQLR_AlterDomain(conn);
			type=1;
			break;
		case SQL_SQL_CONFORMANCE:
			debugPrintf("  infotype: "
					"SQL_SQL_CONFORMANCE\n");
			val.uintval=SQLR_SqlConformance(conn);
			type=1;
			break;
		case SQL_DATETIME_LITERALS:
			debugPrintf("  infotype: "
					"SQL_DATETIME_LITERALS\n");
			val.uintval=SQLR_TimeDateLiterals(conn);
			type=1;
			break;
		case SQL_ASYNC_MODE:
			debugPrintf("  infotype: "
					"SQL_ASYNC_MODE\n");
			// sqlrelay doesn't currently support async mode
			val.uintval=SQL_AM_NONE;
			type=1;
			break;
		case SQL_BATCH_ROW_COUNT:
			debugPrintf("  infotype: "
					"SQL_BATCH_ROW_COUNT\n");
			val.uintval=SQLR_BatchRowCount(conn);
			type=1;
			break;
		case SQL_BATCH_SUPPORT:
			debugPrintf("  infotype: "
					"SQL_BATCH_SUPPORT\n");
			val.uintval=SQLR_BatchSupport(conn);
			type=1;
			break;
		case SQL_CONVERT_WCHAR:
			debugPrintf("  infotype: "
					"SQL_CONVERT_WCHAR\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_INTERVAL_DAY_TIME:
			debugPrintf("  infotype: "
					"SQL_CONVERT_INTERVAL_DAY_TIME\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_INTERVAL_YEAR_MONTH:
			debugPrintf("  infotype: "
					"SQL_CONVERT_INTERVAL_YEAR_MONTH\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_WLONGVARCHAR:
			debugPrintf("  infotype: "
					"SQL_CONVERT_WLONGVARCHAR\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CONVERT_WVARCHAR:
			debugPrintf("  infotype: "
					"SQL_CONVERT_WVARCHAR\n");
			// FIXME: 0 means no no conversions are supported
			val.uintval=0;
			type=1;
			break;
		case SQL_CREATE_ASSERTION:
			debugPrintf("  infotype: "
					"SQL_CREATE_ASSERTION\n");
			val.uintval=SQLR_CreateAssertion(conn);
			type=1;
			break;
		case SQL_CREATE_CHARACTER_SET:
			debugPrintf("  infotype: "
					"SQL_CREATE_CHARACTER_SET\n");
			val.uintval=SQLR_CreateCharacterSet(conn);
			type=1;
			break;
		case SQL_CREATE_COLLATION:
			debugPrintf("  infotype: "
					"SQL_CREATE_COLLATION\n");
			val.uintval=SQLR_CreateCollation(conn);
			type=1;
			break;
		case SQL_CREATE_DOMAIN:
			debugPrintf("  infotype: "
					"SQL_CREATE_DOMAIN\n");
			val.uintval=SQLR_CreateDomain(conn);
			type=1;
			break;
		case SQL_CREATE_SCHEMA:
			debugPrintf("  infotype: "
					"SQL_CREATE_SCHEMA\n");
			val.uintval=SQLR_CreateSchema(conn);
			type=1;
			break;
		case SQL_CREATE_TABLE:
			debugPrintf("  infotype: "
					"SQL_CREATE_TABLE\n");
			val.uintval=SQLR_CreateTable(conn);
			type=1;
			break;
		case SQL_CREATE_TRANSLATION:
			debugPrintf("  infotype: "
					"SQL_CREATE_TRANSLATION\n");
			val.uintval=SQLR_CreateTranslation(conn);
			type=1;
			break;
		case SQL_CREATE_VIEW:
			debugPrintf("  infotype: "
					"SQL_CREATE_VIEW\n");
			val.uintval=SQLR_CreateView(conn);
			type=1;
			break;
		case SQL_DRIVER_HDESC:
			debugPrintf("  unsupported infotype: "
					"SQL_DRIVER_HDESC\n");
			SQLR_ConnSetOptionalFeatureNotImplementedError(conn);
			return SQL_ERROR;
		case SQL_DROP_ASSERTION:
			debugPrintf("  infotype: "
					"SQL_DROP_ASSERTION\n");
			val.uintval=SQLR_DropAssertion(conn);
			type=1;
			break;
		case SQL_DROP_CHARACTER_SET:
			debugPrintf("  infotype: "
					"SQL_DROP_CHARACTER_SET\n");
			val.uintval=SQLR_DropCharacterSet(conn);
			type=1;
			break;
		case SQL_DROP_COLLATION:
			debugPrintf("  infotype: "
					"SQL_DROP_COLLATION\n");
			val.uintval=SQLR_DropCollation(conn);
			type=1;
			break;
		case SQL_DROP_DOMAIN:
			debugPrintf("  infotype: "
					"SQL_DROP_DOMAIN\n");
			val.uintval=SQLR_DropDomain(conn);
			type=1;
			break;
		case SQL_DROP_SCHEMA:
			debugPrintf("  infotype: "
					"SQL_DROP_SCHEMA\n");
			val.uintval=SQLR_DropSchema(conn);
			type=1;
			break;
		case SQL_DROP_TABLE:
			debugPrintf("  infotype: "
					"SQL_DROP_TABLE\n");
			val.uintval=SQLR_DropTable(conn);
			type=1;
			break;
		case SQL_DROP_TRANSLATION:
			debugPrintf("  infotype: "
					"SQL_DROP_TRANSLATION\n");
			val.uintval=SQLR_DropTranslation(conn);
			type=1;
			break;
		case SQL_DROP_VIEW:
			debugPrintf("  infotype: "
					"SQL_DROP_VIEW\n");
			val.uintval=SQLR_DropView(conn);
			type=1;
			break;
		case SQL_DYNAMIC_CURSOR_ATTRIBUTES1:
			debugPrintf("  infotype: "
					"SQL_DYNAMIC_CURSOR_ATTRIBUTES1\n");
			// sqlrelay doesn't support dynamic cursors
			val.uintval=0;
			type=1;
			break;
		case SQL_DYNAMIC_CURSOR_ATTRIBUTES2:
			debugPrintf("  infotype: "
					"SQL_DYNAMIC_CURSOR_ATTRIBUTES2\n");
			// sqlrelay doesn't support dynamic cursors
			val.uintval=0;
			type=1;
			break;
		case SQL_FORWARD_ONLY_CURSOR_ATTRIBUTES1:
			debugPrintf("  infotype: "
				"SQL_FORWARD_ONLY_CURSOR_ATTRIBUTES1\n");
			val.uintval=
				SQLR_ForwardOnlyCursorAttributes1(conn);
			type=1;
			break;
		case SQL_FORWARD_ONLY_CURSOR_ATTRIBUTES2:
			debugPrintf("  infotype: "
				"SQL_FORWARD_ONLY_CURSOR_ATTRIBUTES2\n");
			val.uintval=
				SQLR_ForwardOnlyCursorAttributes2(conn);
			type=1;
			break;
		case SQL_INDEX_KEYWORDS:
			debugPrintf("  infotype: "
					"SQL_INDEX_KEYWORDS\n");
			val.uintval=SQLR_IndexKeywords(conn);
			type=1;
			break;
		case SQL_INFO_SCHEMA_VIEWS:
			debugPrintf("  infotype: "
					"SQL_INFO_SCHEMA_VIEWS\n");
			val.uintval=SQLR_InfoSchemaViews(conn);
			type=1;
			break;
		case SQL_KEYSET_CURSOR_ATTRIBUTES1:
			debugPrintf("  infotype: "
					"SQL_KEYSET_CURSOR_ATTRIBUTES1\n");
			// sqlrelay doesn't support keyset cursors
			val.uintval=0;
			type=1;
			break;
		case SQL_KEYSET_CURSOR_ATTRIBUTES2:
			debugPrintf("  infotype: "
					"SQL_KEYSET_CURSOR_ATTRIBUTES2\n");
			// sqlrelay doesn't support keyset cursors
			val.uintval=0;
			type=1;
			break;
		case SQL_MAX_ASYNC_CONCURRENT_STATEMENTS:
			debugPrintf("  infotype: "
				"SQL_MAX_ASYNC_CONCURRENT_STATEMENTS\n");
			// sqlrelay doesn't currently support async mode
			// 0 means no max or unknown
			val.uintval=0;
			type=1;
			break;
		case SQL_ODBC_INTERFACE_CONFORMANCE:
			debugPrintf("  infotype: "
					"SQL_ODBC_INTERFACE_CONFORMANCE\n");
			val.uintval=SQL_OIC_CORE;
			type=1;
			break;
		case SQL_PARAM_ARRAY_ROW_COUNTS:
			debugPrintf("  infotype: "
					"SQL_PARAM_ARRAY_ROW_COUNTS\n");
			// only a cumulative row count is
			// available, not one count per set
			val.uintval=SQL_PARC_NO_BATCH;
			type=1;
			break;
		case SQL_PARAM_ARRAY_SELECTS:
			debugPrintf("  infotype: "
					"SQL_PARAM_ARRAY_SELECTS\n");
			// result-set-generating statements aren't
			// supported with a parameter array
			val.uintval=SQL_PAS_NO_SELECT;
			type=1;
			break;
		case SQL_SQL92_DATETIME_FUNCTIONS:
			debugPrintf("  infotype: "
					"SQL_SQL92_DATETIME_FUNCTIONS\n");
			val.uintval=SQLR_Sql92DatetimeFunctions(conn);
			type=1;
			break;
		case SQL_SQL92_FOREIGN_KEY_DELETE_RULE:
			debugPrintf("  infotype: "
				"SQL_SQL92_FOREIGN_KEY_DELETE_RULE\n");
			val.uintval=
				SQLR_ForeignKeyDeleteRules(conn);
			type=1;
			break;
		case SQL_SQL92_FOREIGN_KEY_UPDATE_RULE:
			debugPrintf("  infotype: "
				"SQL_SQL92_FOREIGN_KEY_UPDATE_RULE\n");
			val.uintval=
				SQLR_ForeignKeyUpdateRules(conn);
			type=1;
			break;
		case SQL_SQL92_GRANT:
			debugPrintf("  infotype: "
					"SQL_SQL92_GRANT\n");
			val.uintval=SQLR_Grant(conn);
			type=1;
			break;
		case SQL_SQL92_NUMERIC_VALUE_FUNCTIONS:
			debugPrintf("  infotype: "
				"SQL_SQL92_NUMERIC_VALUE_FUNCTIONS\n");
			val.uintval=
				SQLR_Sql92NumericValueFunctions(conn);
			type=1;
			break;
		case SQL_SQL92_PREDICATES:
			debugPrintf("  infotype: "
					"SQL_SQL92_PREDICATES\n");
			val.uintval=SQLR_Predicates(conn);
			type=1;
			break;
		case SQL_SQL92_RELATIONAL_JOIN_OPERATORS:
			debugPrintf("  infotype: "
				"SQL_SQL92_RELATIONAL_JOIN_OPERATORS\n");
			val.uintval=
				SQLR_RelationalJoinOperators(conn);
			type=1;
			break;
		case SQL_SQL92_REVOKE:
			debugPrintf("  infotype: "
					"SQL_SQL92_REVOKE\n");
			val.uintval=SQLR_Revoke(conn);
			type=1;
			break;
		case SQL_SQL92_ROW_VALUE_CONSTRUCTOR:
			debugPrintf("  infotype: "
				"SQL_SQL92_ROW_VALUE_CONSTRUCTOR\n");
			val.uintval=
				SQLR_RowValueConstructor(conn);
			type=1;
			break;
		case SQL_SQL92_STRING_FUNCTIONS:
			debugPrintf("  infotype: "
					"SQL_SQL92_STRING_FUNCTIONS\n");
			val.uintval=SQLR_Sql92StringFunctions(conn);
			type=1;
			break;
		case SQL_SQL92_VALUE_EXPRESSIONS:
			debugPrintf("  infotype: "
				"SQL_SQL92_VALUE_EXPRESSIONS\n");
			val.uintval=SQLR_ValueExpressions(conn);
			type=1;
			break;
		case SQL_STANDARD_CLI_CONFORMANCE:
			debugPrintf("  infotype: "
					"SQL_STANDARD_CLI_CONFORMANCE\n");
			// conservative guess
			val.uintval=SQL_SCC_XOPEN_CLI_VERSION1;
					//SQL_SCC_ISO92_CLI;
			type=1;
			break;
		case SQL_STATIC_CURSOR_ATTRIBUTES1:
			debugPrintf("  infotype: "
					"SQL_STATIC_CURSOR_ATTRIBUTES1\n");
			val.uintval=
				SQLR_StaticCursorAttributes1(conn);
			type=1;
			break;
		case SQL_STATIC_CURSOR_ATTRIBUTES2:
			debugPrintf("  infotype: "
					"SQL_STATIC_CURSOR_ATTRIBUTES2\n");
			val.uintval=
				SQLR_StaticCursorAttributes2(conn);
			type=1;
			break;
		case SQL_AGGREGATE_FUNCTIONS:
			debugPrintf("  infotype: "
					"SQL_AGGREGATE_FUNCTIONS\n");
			val.uintval=SQLR_AggregateFunctions(conn);
			type=1;
			break;
		case SQL_DDL_INDEX:
			debugPrintf("  infotype: "
					"SQL_DDL_INDEX\n");
			val.uintval=SQLR_DdlIndex(conn);
			type=1;
			break;
		case SQL_DM_VER:
			debugPrintf("  infotype: "
					"SQL_DM_VER\n");
			// Really, only the driver manager should
			// implement this.  But, for consistency...
			val.strval="03.80";
			type=0;
			break;
		case SQL_INSERT_STATEMENT:
			debugPrintf("  infotype: "
					"SQL_INSERT_STATEMENT\n");
			val.uintval=SQLR_InsertStatement(conn);
			type=1;
			break;
		#if (ODBCVER >= 0x0380)
		case SQL_ASYNC_DBC_FUNCTIONS:
			debugPrintf("  infotype: "
					"SQL_ASYNC_DBC_FUNCTIONS\n");
			// sqlrelay doesn't currently support async mode
			val.uintval=SQL_ASYNC_DBC_NOT_CAPABLE;
			type=1;
			break;
		#endif
		#endif
		#ifdef SQL_DTC_TRANSITION_COST
		case SQL_DTC_TRANSITION_COST:
			debugPrintf("  unsupported infotype: "
					"SQL_DTC_TRANSITION_COST\n");
			SQLR_ConnSetOptionalFeatureNotImplementedError(conn);
			return SQL_ERROR;
		#endif
		#ifdef SQL_DRIVER_AWARE_POOLING_SUPPORTED
		case SQL_DRIVER_AWARE_POOLING_SUPPORTED:
			debugPrintf("  infotype: "
					"SQL_DRIVER_AWARE_POOLING_SUPPORTED\n");
			val.uintval=SQL_DRIVER_AWARE_POOLING_NOT_CAPABLE;
			type=1;
			break;
		#endif
		#ifdef SQL_ASYNC_NOTIFICATION
		case SQL_ASYNC_NOTIFICATION:
			debugPrintf("  infotype: "
					"SQL_ASYNC_NOTIFICATION\n");
			// sqlrelay doesn't currently support async mode
			val.uintval=SQL_ASYNC_NOTIFICATION_NOT_CAPABLE;
			type=1;
			break;
		#endif
		default:
			debugPrintf("  invalid infotype: %d\n",infotype);
			SQLR_ConnSetOptionalFeatureNotImplementedError(conn);
			return SQL_ERROR;
	}


	// copy out the value and length
	SQLSMALLINT	valuelength=0;
	switch (type) {
		case -1:
			debugPrintf("  (not copying out any value)\n");
			break;
		case 0:
			debugPrintf("  strval: %s\n",val.strval);
			valuelength=charstring::getLength(val.strval);
			debugPrintf("  bufferlength: %d\n",(int)bufferlength);
			if (infovalue && bufferlength) {

				charstring::safeCopy((char *)infovalue,
							bufferlength,
							val.strval);

				// make sure to null-terminate
				// (even if data has to be truncated)
				((char *)infovalue)[bufferlength-1]='\0';

				if (valuelength>bufferlength) {
					debugPrintf("  WARNING! valuelength>"
							"bufferlength\n");
				}
			} else {
				if (!infovalue) {
					debugPrintf("  NULL infovalue "
						"(not copying out strval)\n");
				}
				if (!bufferlength) {
					debugPrintf("  0 bufferlength "
						"(not copying out strval)\n");
				}
			}
			break;
		case 1:
			debugPrintf("  uintval: %d\n",val.uintval);
			valuelength=sizeof(SQLUINTEGER);
			if (infovalue) {
				// bufferlength is ignored for the fixed-size
				// infotypes, but a too-small one is a red flag
				if (bufferlength>0 &&
						bufferlength<(SQLSMALLINT)
						sizeof(SQLUINTEGER)) {
					debugPrintf("  WARNING! bufferlength "
							"too small for "
							"uintval\n");
				}
				*((SQLUINTEGER *)infovalue)=val.uintval;
			} else {
				debugPrintf("  NULL infovalue "
						"(not copying out uintval)\n");
			}
			break;
		case 2:
			debugPrintf("  usmallintval: %d\n",val.usmallintval);
			valuelength=sizeof(SQLUSMALLINT);
			if (infovalue) {
				*((SQLUSMALLINT *)infovalue)=val.usmallintval;
			} else {
				debugPrintf("  NULL infovalue "
						"(not copying out "
						"usmallintval)\n");
			}
			break;
	}
	debugPrintf("  valuelength: %d\n",(int)valuelength);
	if (stringlength) {
		*stringlength=valuelength;
	} else {
		debugPrintf("  NULL stringlength "
					"(not copying out valuelength)\n");
	}

	return SQL_SUCCESS;
}

static SQLRETURN SQLR_SQLGetStmtAttr(SQLHSTMT statementhandle,
					SQLINTEGER attribute,
					SQLPOINTER value,
					SQLINTEGER bufferlength,
					SQLINTEGER *stringlength) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	union {
		rowdesc		*rowdescptrval;
		paramdesc	*paramdescptrval;
		SQLULEN		ulenval;
		SQLUSMALLINT	*usmallintptrval;
		SQLROWSETSIZE	*rowsetsizeptrval;
		SQLPOINTER	ptrval;
	} val;
	int16_t	type=-1;

	switch (attribute) {
		#if (ODBCVER >= 0x0300)
		case SQL_ATTR_APP_ROW_DESC:
			debugPrintf("  attribute: "
					"SQL_ATTR_APP_ROW_DESC\n");
			val.rowdescptrval=stmt->approwdesc;
			type=0;
			break;
		case SQL_ATTR_APP_PARAM_DESC:
			debugPrintf("  attribute: "
					"SQL_ATTR_APP_PARAM_DESC\n");
			val.paramdescptrval=stmt->appparamdesc;
			type=1;
			break;
		case SQL_ATTR_IMP_ROW_DESC:
			debugPrintf("  attribute: "
					"SQL_ATTR_IMP_ROW_DESC\n");
			val.rowdescptrval=stmt->improwdesc;
			type=0;
			break;
		case SQL_ATTR_IMP_PARAM_DESC:
			debugPrintf("  attribute: "
					"SQL_ATTR_IMP_PARAM_DESC\n");
			val.paramdescptrval=stmt->impparamdesc;
			type=1;
			break;
		case SQL_ATTR_CURSOR_SCROLLABLE:
			debugPrintf("  attribute: "
					"SQL_ATTR_CURSOR_SCROLLABLE\n");
			val.ulenval=SQL_NONSCROLLABLE;
			type=2;
			break;
		case SQL_ATTR_CURSOR_SENSITIVITY:
			debugPrintf("  attribute: "
					"SQL_ATTR_CURSOR_SENSITIVITY\n");
			val.ulenval=SQL_INSENSITIVE;
			type=2;
			break;
		#endif
		//case SQL_ATTR_QUERY_TIMEOUT:
		case SQL_QUERY_TIMEOUT:
			debugPrintf("  attribute: "
					"SQL_ATTR_QUERY_TIMEOUT/"
					"SQL_QUERY_TIMEOUT (stub)\n");
			val.ulenval=stmt->attrquerytimeout;
			type=2;
			break;
		//case SQL_ATTR_MAX_ROWS:
		case SQL_MAX_ROWS:
			debugPrintf("  attribute: "
					"SQL_ATTR_MAX_ROWS/"
					"SQL_MAX_ROWS (stub)\n");
			val.ulenval=stmt->attrmaxrows;
			type=2;
			break;
		//case SQL_ATTR_NOSCAN:
		case SQL_NOSCAN:
			debugPrintf("  attribute: "
					"SQL_ATTR_NOSCAN/"
					"SQL_NOSCAN (stub)\n");
			val.ulenval=stmt->attrnoscan;
			type=2;
			break;
		//case SQL_ATTR_MAX_LENGTH:
		case SQL_MAX_LENGTH:
			debugPrintf("  attribute: "
					"SQL_ATTR_MAX_LENGTH/"
					"SQL_MAX_LENGTH (stub)\n");
			val.ulenval=stmt->attrmaxlength;
			type=2;
			break;
		//case SQL_ATTR_ASYNC_ENABLE:
		case SQL_ASYNC_ENABLE:
			debugPrintf("  attribute: "
					"SQL_ATTR_ASYNC_ENABLE/"
					"SQL_ASYNC_ENABLE\n");
			val.ulenval=SQL_ASYNC_ENABLE_OFF;
			type=2;
			break;
		//case SQL_ATTR_ROW_BIND_TYPE:
		case SQL_BIND_TYPE:
			debugPrintf("  attribute: "
					"SQL_ATTR_ROW_BIND_TYPE/"
					"SQL_BIND_TYPE\n");
			val.ulenval=stmt->rowbindtype;
			type=2;
			break;
		//case SQL_ATTR_CURSOR_TYPE:
		case SQL_CURSOR_TYPE:
			debugPrintf("  attribute: "
					"SQL_ATTR_CURSOR_TYPE/"
					"SQL_CURSOR_TYPE\n");
			val.ulenval=SQL_CURSOR_FORWARD_ONLY;
			type=2;
			break;
		//case SQL_ATTR_CONCURRENCY:
		case SQL_CONCURRENCY:
			debugPrintf("  attribute: "
					"SQL_ATTR_CONCURRENCY/"
					"SQL_CONCURRENCY\n");
			val.ulenval=SQL_CONCUR_READ_ONLY;
			type=2;
			break;
		//case SQL_ATTR_KEYSET_SIZE:
		case SQL_KEYSET_SIZE:
			debugPrintf("  attribute: "
					"SQL_ATTR_KEYSET_SIZE/"
					"SQL_KEYSET_SIZE (stub)\n");
			val.ulenval=stmt->attrkeysetsize;
			type=2;
			break;
		case SQL_ROWSET_SIZE:
			debugPrintf("  attribute: "
					"SQL_ROWSET_SIZE\n");
			val.ulenval=stmt->rowsetsize;
			type=2;
			break;
		//case SQL_ATTR_SIMULATE_CURSOR:
		case SQL_SIMULATE_CURSOR:
			debugPrintf("  attribute: "
					"SQL_ATTR_SIMULATE_CURSOR/"
					"SQL_SIMULATE_CURSOR\n");
			// sqlrelay doesn't implement positioned updates,
			// so it can't make uniqueness guarantees
			val.ulenval=SQL_SC_NON_UNIQUE;
			type=2;
			break;
		//case SQL_ATTR_RETRIEVE_DATA:
		case SQL_RETRIEVE_DATA:
			debugPrintf("  attribute: "
					"SQL_ATTR_RETRIEVE_DATA/"
					"SQL_RETRIEVE_DATA (stub)\n");
			val.ulenval=stmt->attrretrievedata;
			type=2;
			break;
		//case SQL_ATTR_USE_BOOKMARKS:
		case SQL_USE_BOOKMARKS:
			debugPrintf("  attribute: "
					"SQL_ATTR_USE_BOOKMARKS/"
					"SQL_USE_BOOKMARKS\n");
			val.ulenval=SQL_UB_OFF;
			type=2;
			break;
		case SQL_GET_BOOKMARK:
			debugPrintf("  attribute: SQL_GET_BOOKMARK\n");
			// sqlrelay doesn't support bookmarks
			SQLR_StmtSetOptionalFeatureNotImplementedError(stmt);
			return SQL_ERROR;
		// case SQL_ATTR_ROW_NUMBER
		case SQL_ROW_NUMBER:
			debugPrintf("  attribute: "
					"SQL_ATTR_ROW_NUMBER/"
					"SQL_ROW_NUMBER\n");
			// currentfetchrow is already the 1-based row number
			// of the current row, but the spec wants 0 if there
			// is no current row
			val.ulenval=(stmt->nodata)?0:stmt->currentfetchrow;
			type=2;
			break;
		#if (ODBCVER >= 0x0300)
		case SQL_ATTR_METADATA_ID:
			debugPrintf("  attribute: SQL_ATTR_METADATA_ID\n");
			// sqlrelay's catalog functions always pattern-match,
			// so they're always operating in SQL_FALSE mode
			val.ulenval=SQL_FALSE;
			type=2;
			break;
		case SQL_ATTR_ENABLE_AUTO_IPD:
			debugPrintf("  attribute: "
					"SQL_ATTR_ENABLE_AUTO_IPD (stub)\n");
			val.ulenval=stmt->attrenableautoipd;
			type=2;
			break;
		case SQL_ATTR_FETCH_BOOKMARK_PTR:
			debugPrintf("  attribute: "
					"SQL_ATTR_FETCH_BOOKMARK_PTR\n");
			// sqlrelay doesn't support bookmarks
			val.ptrval=NULL;
			type=5;
			break;
		case SQL_ATTR_PARAM_BIND_OFFSET_PTR:
			debugPrintf("  attribute: "
					"SQL_ATTR_PARAM_BIND_OFFSET_PTR\n");
			val.ptrval=(SQLPOINTER)stmt->parambindoffsetptr;
			type=5;
			break;
		case SQL_ATTR_PARAM_BIND_TYPE:
			debugPrintf("  attribute: "
					"SQL_ATTR_PARAM_BIND_TYPE\n");
			val.ulenval=stmt->parambindtype;
			type=2;
			break;
		case SQL_ATTR_PARAM_OPERATION_PTR:
			debugPrintf("  attribute: "
					"SQL_ATTR_PARAM_OPERATION_PTR (stub)\n");
			val.usmallintptrval=stmt->paramoperationptr;
			type=3;
			break;
		case SQL_ATTR_PARAM_STATUS_PTR:
			debugPrintf("  attribute: "
					"SQL_ATTR_PARAM_STATUS_PTR\n");
			val.usmallintptrval=stmt->paramstatusptr;
			type=3;
			break;
		case SQL_ATTR_PARAMS_PROCESSED_PTR:
			debugPrintf("  attribute: "
					"SQL_ATTR_PARAMS_PROCESSED_PTR\n");
			val.ptrval=(SQLPOINTER)stmt->paramsprocessed;
			type=5;
			break;
		case SQL_ATTR_PARAMSET_SIZE:
			debugPrintf("  attribute: "
					"SQL_ATTR_PARAMSET_SIZE\n");
			val.ulenval=stmt->paramsetsize;
			type=2;
			break;
		case SQL_ATTR_ROW_BIND_OFFSET_PTR:
			debugPrintf("  attribute: "
					"SQL_ATTR_ROW_BIND_OFFSET_PTR (stub)\n");
			val.ptrval=(SQLPOINTER)stmt->rowbindoffsetptr;
			type=5;
			break;
		case SQL_ATTR_ROW_OPERATION_PTR:
			debugPrintf("  attribute: "
					"SQL_ATTR_ROW_OPERATION_PTR (stub)\n");
			val.usmallintptrval=stmt->rowoperationptr;
			type=3;
			break;
		case SQL_ATTR_ROW_STATUS_PTR:
			debugPrintf("  attribute: "
					"SQL_ATTR_ROW_STATUS_PTR\n");
			val.usmallintptrval=stmt->rowstatusptr;
			type=3;
			break;
		case SQL_ATTR_ROWS_FETCHED_PTR:
			debugPrintf("  attribute: "
					"SQL_ATTR_ROWS_FETCHED_PTR\n");
			val.rowsetsizeptrval=stmt->rowsfetchedptr;
			type=4;
			break;
		case SQL_ATTR_ROW_ARRAY_SIZE:
			debugPrintf("  attribute: "
					"SQL_ATTR_ROW_ARRAY_SIZE\n");
			val.ulenval=stmt->rowarraysize;
			type=2;
			break;
		#endif
		#if (ODBCVER < 0x0300)
		case SQL_STMT_OPT_MAX:
		case SQL_STMT_OPT_MIN:
			// these are sentinel constants marking the range of
			// stmt-option ids, not real attributes
			debugPrintf("  invalid attribute: %d\n",attribute);
			SQLR_StmtSetInvalidAttributeError(stmt);
			return SQL_ERROR;
		#endif
		default:
			debugPrintf("  invalid attribute: %d\n",attribute);
			SQLR_StmtSetOptionalFeatureNotImplementedError(stmt);
			return SQL_ERROR;
	}


	// copy out the value and length
	SQLSMALLINT	valuelength=0;
	switch (type) {
		case -1:
			debugPrintf("  (not copying out any value)\n");
			break;
		case 0:
			if (value) {
				*((rowdesc **)value)=val.rowdescptrval;
				valuelength=sizeof(rowdesc *);
			} else {
				debugPrintf("  NULL value "
						"(not copying out data)\n");
			}
			break;
		case 1:
			if (value) {
				*((paramdesc **)value)=val.paramdescptrval;
				valuelength=sizeof(paramdesc *);
			} else {
				debugPrintf("  NULL value "
						"(not copying out data)\n");
			}
			break;
		case 2:
			if (value) {
				*((SQLULEN *)value)=val.ulenval;
				valuelength=sizeof(SQLULEN);
			} else {
				debugPrintf("  NULL value "
						"(not copying out data)\n");
			}
			break;
		case 3:
			if (value) {
				*((SQLUSMALLINT **)value)=val.usmallintptrval;
				valuelength=sizeof(SQLUSMALLINT *);
			} else {
				debugPrintf("  NULL value "
						"(not copying out data)\n");
			}
			break;
		case 4:
			if (value) {
				*((SQLROWSETSIZE **)value)=val.rowsetsizeptrval;
				valuelength=sizeof(SQLROWSETSIZE *);
			} else {
				debugPrintf("  NULL value "
						"(not copying out data)\n");
			}
			break;
		case 5:
			if (value) {
				*((SQLPOINTER *)value)=val.ptrval;
				valuelength=sizeof(SQLPOINTER);
			} else {
				debugPrintf("  NULL value "
						"(not copying out data)\n");
			}
			break;
	}
	debugPrintf("  valuelength: %d\n",(int)valuelength);
	if (stringlength) {
		*stringlength=valuelength;
	} else {
		debugPrintf("  NULL stringlength "
					"(not copying out valuelength)\n");
	}

	return SQL_SUCCESS;
}

SQLRETURN SQL_API SQLGetStmtAttr(SQLHSTMT statementhandle,
					SQLINTEGER attribute,
					SQLPOINTER value,
					SQLINTEGER bufferlength,
					SQLINTEGER *stringlength) {
	debugFunction();
	return SQLR_SQLGetStmtAttr(statementhandle,attribute,
					value,bufferlength,stringlength);
}

SQLRETURN SQL_API SQLGetStmtOption(SQLHSTMT statementhandle,
					SQLUSMALLINT option,
					SQLPOINTER value) {
	debugFunction();
	return SQLR_SQLGetStmtAttr(statementhandle,option,value,-1,NULL);
}

SQLRETURN SQL_API SQLGetTypeInfo(SQLHSTMT statementhandle,
					SQLSMALLINT type) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	debugPrintf("  type: %d\n",type);

	// remap date/time types to the appropriate odbc2/3 type
	if (stmt->conn->env->odbcversion==SQL_OV_ODBC2) {
		switch (type) {
			case SQL_TYPE_DATE:
				type=SQL_DATE;
				break;
			case SQL_TYPE_TIME:
				type=SQL_TIME;
				break;
			case SQL_TYPE_TIMESTAMP:
				type=SQL_TIMESTAMP;
				break;
		}
	} else {
		switch (type) {
			case SQL_DATE:
				type=SQL_TYPE_DATE;
				break;
			case SQL_TIME:
				type=SQL_TYPE_TIME;
				break;
			case SQL_TIMESTAMP:
				type=SQL_TYPE_TIMESTAMP;
				break;
		}
	}
	debugPrintf("  remapped type: %d\n",type);

	// reinit row indices
	stmt->currentfetchrow=0;
	stmt->currentstartrow=0;
	stmt->currentgetdatarow=0;

	// clear the error
	SQLR_STMTClearError(stmt);

	// map the numeric type to a string
	const char	*typestring="";
	switch (type) {
		case SQL_CHAR:
			typestring="CHAR";
			break;
		case SQL_VARCHAR:
			typestring="VARCHAR";
			break;
		case SQL_LONGVARCHAR:
			typestring="LONGVARCHAR";
			break;
		#ifdef SQL_WCHAR
		case SQL_WCHAR:
			typestring="WCHAR";
			break;
		#endif
		#ifdef SQL_WVARCHAR
		case SQL_WVARCHAR:
			typestring="WVARCHAR";
			break;
		#endif
		#ifdef SQL_WLONGVARCHAR
		case SQL_WLONGVARCHAR:
			typestring="WLONGVARCHAR";
			break;
		#endif
		case SQL_DECIMAL:
			typestring="DECIMAL";
			break;
		case SQL_NUMERIC:
			typestring="NUMERIC";
			break;
		case SQL_SMALLINT:
			typestring="SMALLINT";
			break;
		case SQL_INTEGER:
			typestring="INTEGER";
			break;
		case SQL_REAL:
			typestring="REAL";
			break;
		case SQL_FLOAT:
			typestring="FLOAT";
			break;
		case SQL_DOUBLE:
			typestring="DOUBLE";
			break;
		case SQL_DATE:
		// case SQL_DATETIME:
		// 	(ODBC 3 dup of SQL_DATE)
			typestring="DATE";
			break;
		case SQL_TIME:
		// case SQL_INTERVAL:
		// 	(ODBC 3 dup of SQL_TIME)
			typestring="TIME";
			break;
		case SQL_TIMESTAMP:
			typestring="TIMESTAMP";
			break;
		case SQL_BIT:
			typestring="BIT";
			break;
		case SQL_TINYINT:
			typestring="TINYINT";
			break;
		case SQL_BIGINT:
			typestring="BIGINT";
			break;
		case SQL_BINARY:
			typestring="BINARY";
			break;
		case SQL_VARBINARY:
			typestring="VARBINARY";
			break;
		case SQL_LONGVARBINARY:
			typestring="LONGVARBINARY";
			break;
		case SQL_TYPE_DATE:
			typestring="TYPE_DATE";
			break;
		case SQL_TYPE_TIME:
			typestring="TYPE_TIME";
			break;
		case SQL_TYPE_TIMESTAMP:
			typestring="TYPE_TIMESTAMP";
			break;
		#ifdef SQL_TYPE_UTCDATETIME
		case SQL_TYPE_UTCDATETIME:
			typestring="TYPE_UTCDATETIME";
			break;
		#endif
		#ifdef SQL_TYPE_UTCTIME
		case SQL_TYPE_UCTTIME:
			typestring="TYPE_UTCTIME";
			break;
		#endif
		case SQL_INTERVAL_MONTH:
			typestring="INTERVAL_MONTH";
			break;
		case SQL_INTERVAL_YEAR:
			typestring="INTERVAL_YEAR";
			break;
		case SQL_INTERVAL_YEAR_TO_MONTH:
			typestring="INTERVAL_YEAR_TO_MONTH";
			break;
		case SQL_INTERVAL_DAY:
			typestring="INTERVAL_DAY";
			break;
		case SQL_INTERVAL_HOUR:
			typestring="INTERVAL_HOUR";
			break;
		case SQL_INTERVAL_MINUTE:
			typestring="INTERVAL_MINUTE";
			break;
		case SQL_INTERVAL_SECOND:
			typestring="INTERVAL_SECOND";
			break;
		case SQL_INTERVAL_DAY_TO_HOUR:
			typestring="INTERVAL_DAY_TO_HOUR";
			break;
		case SQL_INTERVAL_DAY_TO_MINUTE:
			typestring="INTERVAL_DAY_TO_MINUTE";
			break;
		case SQL_INTERVAL_DAY_TO_SECOND:
			typestring="INTERVAL_DAY_TO_SECOND";
			break;
		case SQL_INTERVAL_HOUR_TO_MINUTE:
			typestring="INTERVAL_HOUR_TO_MINUTE";
			break;
		case SQL_INTERVAL_HOUR_TO_SECOND:
			typestring="INTERVAL_HOUR_TO_SECOND";
			break;
		case SQL_INTERVAL_MINUTE_TO_SECOND:
			typestring="INTERVAL_MINUTE_TO_SECOND";
			break;
		case SQL_GUID:
			typestring="GUID";
			break;
		case SQL_ALL_TYPES:
			typestring="*";
			break;
		default:
			typestring="";
			break;
	}

	// get the type info
	SQLRETURN	retval=(stmt->cur->getTypeInfoList(typestring,
						SQLRCLIENTLISTFORMAT_ODBC))?
						SQL_SUCCESS:SQL_ERROR;

	// the statement has been executed
	stmt->executed=true;
	stmt->nodata=false;

	debugPrintf("  %s\n",(retval==SQL_SUCCESS)?"success":"error");

	// handle errors
	if (retval!=SQL_SUCCESS) {
		SQLR_STMTSetError(stmt,stmt->cur->errorMessage(),
					stmt->cur->errorNumber(),
					stmt->cur->errorSqlState());
	}
	return retval;
}

SQLRETURN SQL_API SQLNumResultCols(SQLHSTMT statementhandle,
					SQLSMALLINT *columncount) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	SQLRETURN	result=SQL_SUCCESS;

	// Some dbs apparently support this after the prepare phase, prior
	// to execution.  SQL Relay doesn't but we can fake that by executing
	// here and bypassing the next attempt to execute.
	if (!stmt->executed) {
		debugPrintf("  not executed yet...\n");
		stmt->executedbynumresultcolsresult=SQLR_SQLExecute(stmt);
		stmt->executedbynumresultcols=true;
		result=stmt->executedbynumresultcolsresult;
	}

	*columncount=(SQLSMALLINT)stmt->cur->colCount();
	debugPrintf("  columncount: %d\n",(int)*columncount);

	return result;
}

SQLRETURN SQL_API SQLParamData(SQLHSTMT statementhandle,
					SQLPOINTER *value) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// We're faking SQLBindParameter data-at-exec by:
	// * tracking the data-at-exec binds in SQLBindParameter
	// * deferring SQLExecDirect/Execute
	// * buffering the data locally in SQLParamData/SQLPutData
	// * binding the buffered data data
	// * then finally actually running SQLExecDirect/Execute

	// bail if there is no data-at-exec
	if (!stmt->dataatexec) {
		debugPrintf("  no data-at-exec detected\n");
		return SQL_SUCCESS;
	}

	// if there's an existing putdata then bind it
	if (stmt->putdatabind) {
		char	*parametername=charstring::parseNumber(
						stmt->putdatabind);
		debugPrintf("  parametername: %s\n",
					parametername);
		// dispatch on the type recorded by SQLBindParameter
		inputbind	*ib=NULL;
		stmt->inputbinds.getValue(stmt->putdatabind,&ib);
		if (ib && ib->valuetype==SQL_C_BINARY) {
			debugPrintf("  putting %d binary bytes\n",
					stmt->putdatabuffer.getSize());
			stmt->cur->inputBindBlob(parametername,
				(const char *)
					stmt->putdatabuffer.getBuffer(),
				stmt->putdatabuffer.getSize());
		} else if (ib && (ib->parametertype==SQL_LONGVARCHAR ||
					ib->parametertype==SQL_WLONGVARCHAR)) {
			debugPrintf("  putting %d clob bytes\n",
					stmt->putdatabuffer.getSize());
			stmt->cur->inputBindClob(parametername,
				(const char *)
					stmt->putdatabuffer.getBuffer(),
				stmt->putdatabuffer.getSize());
		} else {
			debugPrintf("  value: \"%.*s\"\n",
					(int)stmt->putdatabuffer.getSize(),
					stmt->putdatabuffer.getBuffer());
			stmt->cur->inputBind(parametername,
				(const char *)
					stmt->putdatabuffer.getBuffer(),
				stmt->putdatabuffer.getSize());
		}
		delete[] parametername;
	}

	// get the data-at-exec keys (parameter numbers)
	if (!stmt->dataatexeckeys) {
		debugPrintf("  getting keys\n");
		stmt->dataatexeckeys=stmt->dataatexecdict.getKeys();
	}

	// if there's a data-at-exec buffer then return it,
	// and remove it from the dictionary
	if (stmt->dataatexeckeys->getCount()) {

		// get the first bind number
		listnode<SQLUSMALLINT>	*keynode=
					stmt->dataatexeckeys->getFirst();
		SQLUSMALLINT		key=keynode->getValue();

		// get the corresponding bind buffer
		SQLPOINTER	val=stmt->dataatexecdict.getValue(key);

		// keep track of the bind number
		stmt->putdatabind=key;
		debugPrintf("  put-data bind: %d\n",stmt->putdatabind);

		// pass the buffer out
		if (value) {
			*value=val;
		}

		// remove the buffer and key
		stmt->dataatexecdict.remove(key);
		stmt->dataatexeckeys->remove(keynode);

		// reset the put data buffer
		stmt->putdatabuffer.clear();

		// return "need data"
		debugPrintf("  SQL NEED DATA\n");
		return SQL_NEED_DATA;
	}

	// reset the various data-at-exec related things
	// (do this prior to execute to prevent looping forever)
	// FIXME: also reset in SQLFreeStmt?
	stmt->dataatexec=false;
	// dataatexeckeys is the dictionary's internal keylist, which the
	// dictionary owns and frees, so don't delete it here
	stmt->dataatexeckeys=NULL;
	stmt->putdatabind=0;
	stmt->putdatabuffer.clear();

	// The cursor was already prepared, so just execute it.  Re-preparing
	// here would discard the data-at-exec binds that SQLPutData and
	// SQLParamData just set on the cursor.
	SQLRETURN	retval=SQL_ERROR;
	{
		debugPrintf("  exececuting...\n");
		// the original SQLExecute/SQLExecDirect already captured
		// non-data-at-exec input binds; the application's buffers for
		// those may be stale now that SQLPutData has run, so don't
		// re-read them here
		retval=SQLR_SQLExecute(statementhandle,false);
	}

	return retval;
}

SQLRETURN SQL_API SQLPrepare(SQLHSTMT statementhandle,
					SQLCHAR *statementtext,
					SQLINTEGER textlength) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// trim query
	uint32_t	statementtextlength=SQLR_TrimQuery(
						statementtext,textlength);

	// prepare the query
	#ifdef DEBUG_MESSAGES
	stringbuffer	debugstr;
	debugstr.append(statementtext,statementtextlength);
	debugPrintf("  statement: \"%s\",%d)\n",
			debugstr.getString(),(int)statementtextlength);
	#endif
	stmt->cur->prepareQuery((const char *)statementtext,
						statementtextlength);

	// the statement has not been executed yet
	stmt->executed=false;
	stmt->executedbynumresultcols=false;

	return SQL_SUCCESS;
}

SQLRETURN SQL_API SQLPutData(SQLHSTMT statementhandle,
					SQLPOINTER data,
					SQLLEN strlen_or_ind) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// We're faking SQLBindParameter data-at-exec below.
	// See SQLParamData for more details.

	// deal with invalid buffers/lengths
	if (strlen_or_ind<0 && strlen_or_ind!=SQL_NTS) {
		SQLR_STMTSetError(stmt,
			"Invalid string or buffer length",0,"HY090");
	}
	if (strlen_or_ind && !data) {
		SQLR_STMTSetError(stmt,
			"Invalid use of null pointer",0,"HY009");
	}

	// handle null-terminated strings
	if (strlen_or_ind==SQL_NTS) {
		strlen_or_ind=charstring::getLength((const char *)data);
	}

	// handle null/empty data
	if (!strlen_or_ind || strlen_or_ind==SQL_NULL_DATA) {
		debugPrintf("  strlen_or_ind 0 or NULL\n");
		debugPrintf("  not copying out any data\n");
		return SQL_SUCCESS;
	}

	// FIXME: for now we only support SQL_C_DATA, but eventually we'll
	// need to do some type-checking here and print out debug for
	// different data types in different ways
	debugPrintf("  strlen_or_ind   : %lld\n",strlen_or_ind);
	debugPrintf("  copying out data: \"%.*s\"\n",(int)strlen_or_ind,data);

	// copy data to putdata
	stmt->putdatabuffer.append((byte_t *)data,strlen_or_ind);

	return SQL_SUCCESS;
}

SQLRETURN SQL_API SQLRowCount(SQLHSTMT statementhandle,
					SQLLEN *rowcount) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// after an array execute, report the total across the parameter sets
	uint64_t	rows=(stmt->arrayexecuted)?
				stmt->arrayaffectedrows:
				stmt->cur->affectedRows();

	if (rowcount) {
		*rowcount=(SQLLEN)rows;
		debugPrintf("  rowcount: %lld\n",(int64_t)*rowcount);
	} else {
		debugPrintf("  rowcount is null (not copying out %lld)\n",rows);
	}

	return SQL_SUCCESS;
}

static SQLRETURN SQLR_SQLSetConnectAttr(SQLHDBC connectionhandle,
					SQLINTEGER attribute,
					SQLPOINTER value,
					SQLINTEGER stringlength) {
	debugFunction();

	CONN	*conn=(CONN *)connectionhandle;
	if ((connectionhandle==SQL_NULL_HANDLE || !conn) &&
			(attribute==SQL_AUTOCOMMIT ||
			attribute==SQL_ATTR_METADATA_ID)) {
		debugPrintf("  attribute: %d\n",attribute);
		debugPrintf("  NULL conn handle\n");
		return SQL_INVALID_HANDLE;
	}

	union {
		const char	*strval;
		SQLUINTEGER	uintval;
		SQLPOINTER	ptrval;
	} val;
	val.ptrval=value;

	switch (attribute) {
		#ifdef SQL_AUTOCOMMIT
		case SQL_AUTOCOMMIT:
		{
			// In both cases below, if the sqlrelay connection is
			// valid then immediately set autoconf on/off.
			//
			// Otherwise set a flag in the CONN to that it will
			// be set on/off when the sqlrelay connection becomes
			// valid.

			debugPrintf("  attribute: SQL_AUTOCOMMIT\n");
			debugPrintf("  val: %lld\n",(uint64_t)val.uintval);
			if (val.uintval==SQL_AUTOCOMMIT_ON) {
				debugPrintf("  ON\n");
				if (conn->con) {
					if (conn->con->autoCommitOn()) {
						debugPrintf("  success\n");
						return SQL_SUCCESS;
					}
					SQLR_CONNSetError(conn,
						conn->con->errorMessage(),
						conn->con->errorNumber(),
						conn->con->errorSqlState());
					debugPrintf("  failed\n");
					return SQL_ERROR;
				} else {
					conn->setautocommiton=true;
					return SQL_SUCCESS;
				}
			} else if (val.uintval==SQL_AUTOCOMMIT_OFF) {
				debugPrintf("  OFF\n");
				if (conn->con) {
					if (conn->con->autoCommitOff()) {
						debugPrintf("  success\n");
						return SQL_SUCCESS;
					}
					SQLR_CONNSetError(conn,
						conn->con->errorMessage(),
						conn->con->errorNumber(),
						conn->con->errorSqlState());
					debugPrintf("  failed\n");
					return SQL_ERROR;
				} else {
					conn->setautocommitoff=true;
					return SQL_SUCCESS;
				}
			}
			debugPrintf("  unsupported val: %d "
					"(returning success)\n",
					val.uintval);
			return SQL_SUCCESS;
		}
		#endif

 		case SQL_ACCESS_MODE:
 			debugPrintf("  attribute: SQL_ACCESS_MODE (stub)\n");
			debugPrintf("  val: %lld\n",(uint64_t)val.uintval);
			conn->attraccessmode=val.uintval;
			return SQL_SUCCESS;
		case SQL_LOGIN_TIMEOUT:
			debugPrintf("  attribute: SQL_LOGIN_TIMEOUT (stub)\n");
			debugPrintf("  val: %lld\n",(uint64_t)val.uintval);
			conn->attrlogintimeout=val.uintval;
			return SQL_SUCCESS;
		case SQL_OPT_TRACE:
			debugPrintf("  attribute: SQL_OPT_TRACE (stub)\n");
			debugPrintf("  val: %lld\n",(uint64_t)val.uintval);
			conn->attropttrace=val.uintval;
			return SQL_SUCCESS;
		case SQL_OPT_TRACEFILE:
			debugPrintf("  attribute: SQL_OPT_TRACEFILE (stub)\n");
			debugPrintf("  val: %s\n",
					(val.strval)?val.strval:"");
			charstring::safeCopy(conn->attropttracefile,
					sizeof(conn->attropttracefile),
					(val.strval)?val.strval:"");
			return SQL_SUCCESS;
		case SQL_TRANSLATE_DLL:
			debugPrintf("  attribute: SQL_TRANSLATE_DLL (stub)\n");
			debugPrintf("  val: %s\n",
					(val.strval)?val.strval:"");
			charstring::safeCopy(conn->attrtranslatedll,
					sizeof(conn->attrtranslatedll),
					(val.strval)?val.strval:"");
			return SQL_SUCCESS;
		case SQL_TRANSLATE_OPTION:
			debugPrintf("  attribute: SQL_TRANSLATE_OPTION "
								"(stub)\n");
			debugPrintf("  val: %lld\n",(uint64_t)val.uintval);
			conn->attrtranslateoption=val.uintval;
			return SQL_SUCCESS;
		case SQL_TXN_ISOLATION:
			// set the isolation level now if connected, otherwise
			// flag it to be set when the connection is made

			debugPrintf("  attribute: SQL_TXN_ISOLATION\n");
			debugPrintf("  val: %lld\n",(uint64_t)val.uintval);
			if (conn->con) {
				if (!SQLR_SetIsolationLevel(
						connectionhandle,val.uintval)) {
					SQLR_CONNSetError(conn,
						conn->con->errorMessage(),
						conn->con->errorNumber(),
						conn->con->errorSqlState());
					debugPrintf("  failed\n");
					return SQL_ERROR;
				}
			} else {
				conn->setisolationlevel=true;
				conn->isolationleveltoset=val.uintval;
			}
			debugPrintf("  success\n");
			return SQL_SUCCESS;
		//case SQL_ATTR_CURRENT_CATALOG:
		//	(dup of SQL_CURRENT_QUALIFIER)
		case SQL_CURRENT_QUALIFIER:
			debugPrintf("  attribute: SQL_CURRENT_QUALIFIER/"
					"SQL_ATTR_CURRENT_CATALOG (stub)\n");
			debugPrintf("  val: %s\n",
					(val.strval)?val.strval:"");
			charstring::safeCopy(conn->attrcurrentcatalog,
					sizeof(conn->attrcurrentcatalog),
					(val.strval)?val.strval:"");
			return SQL_SUCCESS;
		case SQL_ODBC_CURSORS:
			debugPrintf("  attribute: SQL_ODBC_CURSORS (stub)\n");
			debugPrintf("  val: %lld\n",(uint64_t)val.uintval);
			conn->attrodbccursors=val.uintval;
			return SQL_SUCCESS;
		case SQL_QUIET_MODE:
			debugPrintf("  attribute: SQL_QUIET_MODE (stub)\n");
			debugPrintf("  val: %p\n",val.ptrval);
			conn->attrquietmode=val.ptrval;
			return SQL_SUCCESS;
		case SQL_PACKET_SIZE:
			debugPrintf("  attribute: SQL_PACKET_SIZE (stub)\n");
			debugPrintf("  val: %lld\n",(uint64_t)val.uintval);
			conn->attrpacketsize=val.uintval;
			return SQL_SUCCESS;
	#if (ODBCVER >= 0x0300)
		case SQL_ATTR_CONNECTION_TIMEOUT:
			debugPrintf("  attribute: "
					"SQL_ATTR_CONNECTION_TIMEOUT\n");
			debugPrintf("  val: %lld\n",(uint64_t)val.uintval);
			conn->con->setConnectTimeout((int32_t)val.uintval,0);
			return SQL_SUCCESS;
		case SQL_ATTR_ASYNC_ENABLE:
			debugPrintf("  attribute: SQL_ATTR_ASYNC_ENABLE\n");
			debugPrintf("  val: %lld\n",(uint64_t)val.uintval);
			// sqlrelay doesn't support async mode
			if (val.uintval==SQL_ASYNC_ENABLE_ON) {
				conn->attrasyncenable=SQL_ASYNC_ENABLE_OFF;
				SQLR_ConnSetOptionValueChangedError(conn);
				return SQL_SUCCESS_WITH_INFO;
			}
			conn->attrasyncenable=val.uintval;
			return SQL_SUCCESS;
		case SQL_ATTR_DISCONNECT_BEHAVIOR:
			debugPrintf("  attribute: SQL_ATTR_DISCONNECT_BEHAVIOR "
								"(stub)\n");
			debugPrintf("  val: %lld\n",(uint64_t)val.uintval);
			conn->attrdisconnectbehavior=val.uintval;
			return SQL_SUCCESS;
		case SQL_ATTR_ENLIST_IN_DTC:
			debugPrintf("  attribute: SQL_ATTR_ENLIST_IN_DTC "
								"(stub)\n");
			debugPrintf("  val: %p\n",val.ptrval);
			conn->attrenlistindtc=val.ptrval;
			return SQL_SUCCESS;
		case SQL_ATTR_ENLIST_IN_XA:
			debugPrintf("  attribute: SQL_ATTR_ENLIST_IN_XA "
								"(stub)\n");
			debugPrintf("  val: %p\n",val.ptrval);
			conn->attrenlistinxa=val.ptrval;
			return SQL_SUCCESS;
		case SQL_ATTR_AUTO_IPD:
			debugPrintf("  attribute: SQL_ATTR_AUTO_IPD (stub)\n");
			debugPrintf("  val: %lld\n",(uint64_t)val.uintval);
			conn->attrautoipd=val.uintval;
			return SQL_SUCCESS;
		case SQL_ATTR_METADATA_ID:
			debugPrintf("  attribute: SQL_ATTR_METADATA_ID\n");
			debugPrintf("  val: %lld\n",(uint64_t)val.uintval);
			// sqlrelay's catalog functions always pattern-match,
			// so SQL_TRUE (treat args as quoted identifiers) isn't
			// implementable
			if (val.uintval==SQL_TRUE) {
				SQLR_ConnSetOptionValueChangedError(conn);
				return SQL_SUCCESS_WITH_INFO;
			}
			return SQL_SUCCESS;
	#endif
	#if defined(SQL_ATTR_ANSI_APP)
		case SQL_ATTR_ANSI_APP:
			debugPrintf("  attribute: SQL_ATTR_ANSI_APP "
							"(stub)\n");
			debugPrintf("  val: %lld\n",(uint64_t)val.uintval);
			conn->attransiapp=val.uintval;
			return SQL_SUCCESS;
	#endif
	#if defined(SQL_ATTR_RESET_CONNECTION)
		case SQL_ATTR_RESET_CONNECTION:
			debugPrintf("  attribute: "
					"SQL_ATTR_RESET_CONNECTION (stub)\n");
			debugPrintf("  val: %lld\n",(uint64_t)val.uintval);
			conn->attrresetconnection=val.uintval;
			return SQL_SUCCESS;
	#endif
	#if defined(SQL_ATTR_ASYNC_DBC_FUNCTIONS_ENABLE)
		case SQL_ATTR_ASYNC_DBC_FUNCTIONS_ENABLE:
			debugPrintf("  attribute: "
				"SQL_ATTR_ASYNC_DBC_FUNCTIONS_ENABLE "
							"(stub)\n");
			debugPrintf("  val: %lld\n",(uint64_t)val.uintval);
			conn->attrasyncdbcfunctionsenable=val.uintval;
			return SQL_SUCCESS;
	#endif
	#if defined(SQL_ATTR_DRIVER_THREADING)
		case SQL_ATTR_DRIVER_THREADING:
			debugPrintf("  attribute: "
					"SQL_ATTR_DRIVER_THREADING "
							"(stub)\n");
			debugPrintf("  val: %lld\n",(uint64_t)val.uintval);
			conn->attrdriverthreading=val.uintval;
			return SQL_SUCCESS;
	#endif
	#if defined(SQL_ATTR_DBC_INFO_TOKEN)
		case SQL_ATTR_DBC_INFO_TOKEN:
			debugPrintf("  attribute: "
					"SQL_ATTR_DBC_INFO_TOKEN (stub)\n");
			debugPrintf("  val: %p\n",val.ptrval);
			conn->attrdbcinfotoken=val.ptrval;
			return SQL_SUCCESS;
	#endif
		// MS SQL Server-specific calls...
		case 1041:
			debugPrintf("  attribute: 1041 "
					"(license file)\n");
			// SQL Relay doesn't need to do anything with this
			return SQL_SUCCESS;
		case 1042:
			debugPrintf("  attribute: 1042 "
					"(license file password)\n");
			// SQL Relay doesn't need to do anything with this
			return SQL_SUCCESS;
		default:
			debugPrintf("  invalid attribute: %d\n",attribute);
			SQLR_ConnSetOptionalFeatureNotImplementedError(conn);
			return SQL_ERROR;
	}

	return SQL_ERROR;
}

SQLRETURN SQL_API SQLSetConnectAttr(SQLHDBC connectionhandle,
					SQLINTEGER attribute,
					SQLPOINTER value,
					SQLINTEGER stringlength) {
	debugFunction();
	return SQLR_SQLSetConnectAttr(connectionhandle,attribute,
						value,stringlength);
}

SQLRETURN SQL_API SQLSetConnectOption(SQLHDBC connectionhandle,
					SQLUSMALLINT option,
					SQLULEN value) {
	debugFunction();

	// FIXME:
	// In ODBC2, this method can set some statement-level attributes,
	// which become the defaults for future statements:
	// http://os2ports.os2site.com/pub/DB2/db2l0/db2l0225.htm#HDRWQ3521
	// https://docs.microsoft.com/en-us/sql/odbc/reference/appendixes/sqlsetconnectoption-mapping

	return SQLR_SQLSetConnectAttr(connectionhandle,option,
						(SQLPOINTER)value,0);
}

SQLRETURN SQL_API SQLSetCursorName(SQLHSTMT statementhandle,
					SQLCHAR *cursorname,
					SQLSMALLINT namelength) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	delete[] stmt->name;
	if (namelength==SQL_NTS) {
		stmt->name=charstring::duplicate((const char *)cursorname);
	} else {
		stmt->name=charstring::duplicate((const char *)cursorname,
								namelength);
	}

	// send the name to the server too
	stmt->cur->setCursorName(stmt->name);

	return SQL_SUCCESS;
}

SQLRETURN SQL_API SQLSetDescField(SQLHDESC DescriptorHandle,
					SQLSMALLINT RecNumber,
					SQLSMALLINT FieldIdentifier,
					SQLPOINTER Value,
					SQLINTEGER BufferLength) {
	debugFunction();
	// not supported
	return SQL_ERROR;
}

SQLRETURN SQL_API SQLSetDescRec(SQLHDESC DescriptorHandle,
					SQLSMALLINT RecNumber,
					SQLSMALLINT Type,
					SQLSMALLINT SubType,
					SQLLEN Length,
					SQLSMALLINT Precision,
					SQLSMALLINT Scale,
					SQLPOINTER Data,
					SQLLEN *StringLength,
					SQLLEN *Indicator) {
	debugFunction();
	// not supported
	return SQL_ERROR;
}

SQLRETURN SQL_API SQLSetEnvAttr(SQLHENV environmenthandle,
					SQLINTEGER attribute,
					SQLPOINTER value,
					SQLINTEGER stringlength) {
	debugFunction();

	ENV	*env=(ENV *)environmenthandle;
	if (environmenthandle==SQL_NULL_HENV || !env) {
		debugPrintf("  NULL env handle\n");
		return SQL_INVALID_HANDLE;
	}

	// use reinterpret_cast and assignment to smaller
	// sized value to avoid compiler warnings
	SQLUINTEGER	val=reinterpret_cast<uint64_t>(value);

	switch (attribute) {
		case SQL_ATTR_OUTPUT_NTS:
			debugPrintf("  attribute: "
				"SQL_ATTR_OUTPUT_NTS: %lld\n",
				(uint64_t)val);
			// this can't be set to false
			return (val==SQL_TRUE)?SQL_SUCCESS:SQL_ERROR;
		case SQL_ATTR_ODBC_VERSION:
			debugPrintf("  attribute: "
				"SQL_ATTR_ODBC_VERSION: %lld\n",
				(uint64_t)val);
			switch (val) {
				case SQL_OV_ODBC2:
					env->odbcversion=SQL_OV_ODBC2;
					break;
				#if (ODBCVER >= 0x0300)
				case SQL_OV_ODBC3:
					env->odbcversion=SQL_OV_ODBC3;
					break;
				#endif
			}
			debugPrintf("  odbcversion: %lld\n",
					(int64_t)env->odbcversion);
			return SQL_SUCCESS;
		case SQL_ATTR_CONNECTION_POOLING:
			debugPrintf("  attribute: "
				"SQL_ATTR_CONNECTION_POOLING: %lld\n",
				(uint64_t)val);
			// this can't be set on
			return (val==SQL_CP_OFF)?SQL_SUCCESS:SQL_ERROR;
		case SQL_ATTR_CP_MATCH:
			debugPrintf("  attribute: "
				"SQL_ATTR_CP_MATCH: %lld\n",
				(uint64_t)val);
			// this can't be set to anything but default
			return (val==SQL_CP_MATCH_DEFAULT)?
						SQL_SUCCESS:SQL_ERROR;
		default:
			debugPrintf("  unsupported attribute: %d\n",attribute);
			return SQL_SUCCESS;
	}
}

SQLRETURN SQL_API SQLSetParam(SQLHSTMT statementhandle,
					SQLUSMALLINT parameternumber,
					SQLSMALLINT valuetype,
					SQLSMALLINT parametertype,
					SQLULEN lengthprecision,
					SQLSMALLINT parameterscale,
					SQLPOINTER parametervalue,
					SQLLEN *strlen_or_ind) {
	debugFunction();
	return SQLR_SQLBindParameter(statementhandle,
					parameternumber,
					SQL_PARAM_INPUT,
					valuetype,
					parametertype,
					lengthprecision,
					parameterscale,
					parametervalue,
					0,
					strlen_or_ind);
}

static SQLRETURN SQLR_SQLSetStmtAttr(SQLHSTMT statementhandle,
					SQLINTEGER attribute,
					SQLPOINTER value,
					SQLINTEGER stringlength) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  attribute: %d\n",attribute);
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	switch (attribute) {
		#if (ODBCVER >= 0x0300)
		case SQL_ATTR_APP_ROW_DESC:
			debugPrintf("  attribute: SQL_ATTR_APP_ROW_DESC\n");
			stmt->approwdesc=(rowdesc *)value;
			if (stmt->approwdesc==SQL_NULL_DESC) {
				stmt->approwdesc=stmt->improwdesc;
			}
			return SQL_SUCCESS;
		case SQL_ATTR_APP_PARAM_DESC:
			debugPrintf("  attribute: SQL_ATTR_APP_PARAM_DESC\n");
			stmt->appparamdesc=(paramdesc *)value;
			if (stmt->appparamdesc==SQL_NULL_DESC) {
				stmt->appparamdesc=stmt->impparamdesc;
			}
			return SQL_SUCCESS;
		case SQL_ATTR_IMP_ROW_DESC:
			debugPrintf("  attribute: SQL_ATTR_IMP_ROW_DESC\n");
			// read-only
			SQLR_StmtSetInvalidAttributeError(stmt);
			return SQL_ERROR;
		case SQL_ATTR_IMP_PARAM_DESC:
			debugPrintf("  attribute: SQL_ATTR_IMP_PARAM_DESC\n");
			// read-only
			SQLR_StmtSetInvalidAttributeError(stmt);
			return SQL_ERROR;
		case SQL_ATTR_CURSOR_SCROLLABLE:
			{
			SQLULEN	val=(SQLULEN)(uint64_t)value;
			debugPrintf("  attribute: "
					"SQL_ATTR_CURSOR_SCROLLABLE: "
						"%lld\n",(uint64_t)val);
			// sqlrelay only supports SQL_NONSCROLLABLE
			if (val!=SQL_NONSCROLLABLE) {
				SQLR_StmtSetOptionValueChangedError(stmt);
				return SQL_SUCCESS_WITH_INFO;
			}
			return SQL_SUCCESS;
			}
		case SQL_ATTR_CURSOR_SENSITIVITY:
			{
			SQLULEN	val=(SQLULEN)(uint64_t)value;
			debugPrintf("  attribute: "
					"SQL_ATTR_CURSOR_SENSITIVITY: "
						"%lld\n",(uint64_t)val);
			// sqlrelay doesn't support SQL_SENSITIVE
			if (val==SQL_SENSITIVE) {
				SQLR_StmtSetOptionValueChangedError(stmt);
				return SQL_SUCCESS_WITH_INFO;
			}
			return SQL_SUCCESS;
			}
		#endif
		//case SQL_ATTR_QUERY_TIMEOUT:
		case SQL_QUERY_TIMEOUT:
			debugPrintf("  attribute: "
					"SQL_ATTR_QUERY_TIMEOUT/"
					"SQL_QUERY_TIMEOUT (stub)\n");
			debugPrintf("  val: %lld\n",(uint64_t)value);
			stmt->attrquerytimeout=(SQLULEN)(uint64_t)value;
			return SQL_SUCCESS;
		//case SQL_ATTR_MAX_ROWS:
		case SQL_MAX_ROWS:
			debugPrintf("  attribute: "
					"SQL_ATTR_MAX_ROWS/"
					"SQL_MAX_ROWS (stub)\n");
			debugPrintf("  val: %lld\n",(uint64_t)value);
			stmt->attrmaxrows=(SQLULEN)(uint64_t)value;
			return SQL_SUCCESS;
		//case SQL_ATTR_NOSCAN:
		case SQL_NOSCAN:
			debugPrintf("  attribute: "
					"SQL_ATTR_NOSCAN/"
					"SQL_NOSCAN (stub)\n");
			debugPrintf("  val: %lld\n",(uint64_t)value);
			stmt->attrnoscan=(SQLULEN)(uint64_t)value;
			return SQL_SUCCESS;
		//case SQL_ATTR_MAX_LENGTH:
		case SQL_MAX_LENGTH:
			debugPrintf("  attribute: "
					"SQL_ATTR_MAX_LENGTH/"
					"SQL_MAX_LENGTH (stub)\n");
			debugPrintf("  val: %lld\n",(uint64_t)value);
			stmt->attrmaxlength=(SQLULEN)(uint64_t)value;
			return SQL_SUCCESS;
		case SQL_ASYNC_ENABLE:
			{
			SQLULEN	val=(SQLULEN)(uint64_t)value;
			debugPrintf("  attribute: "
					"SQL_ATTR_ASYNC_ENABLE/"
					"SQL_ASYNC_ENABLE: "
						"%lld\n",(uint64_t)val);
			// sqlrelay doesn't support async mode
			if (val==SQL_ASYNC_ENABLE_ON) {
				SQLR_StmtSetOptionValueChangedError(stmt);
				return SQL_SUCCESS_WITH_INFO;
			}
			return SQL_SUCCESS;
			}
		//case SQL_ATTR_ROW_BIND_TYPE:
		case SQL_BIND_TYPE:
			debugPrintf("  attribute: "
					"SQL_ATTR_ROW_BIND_TYPE/"
					"SQL_BIND_TYPE: "
					"%lld\n",(uint64_t)value);
			stmt->rowbindtype=(SQLULEN)(uint64_t)value;
			return SQL_SUCCESS;
		//case SQL_ATTR_CURSOR_TYPE:
		case SQL_CURSOR_TYPE:
			{
			SQLULEN	val=(SQLULEN)(uint64_t)value;
			debugPrintf("  attribute: "
					"SQL_ATTR_CURSOR_TYPE/"
					"SQL_CURSOR_TYPE: "
						"%lld\n",(uint64_t)val);
			// sqlrelay only supports forward-only cursors
			if (val!=SQL_CURSOR_FORWARD_ONLY) {
				SQLR_StmtSetOptionValueChangedError(stmt);
				return SQL_SUCCESS_WITH_INFO;
			}
			return SQL_SUCCESS;
			}
		//case SQL_ATTR_CONCURRENCY:
		case SQL_CONCURRENCY:
			{
			SQLULEN	val=(SQLULEN)(uint64_t)value;
			debugPrintf("  attribute: "
					"SQL_ATTR_CONCURRENCY/"
					"SQL_CONCURRENCY: "
						"%lld\n",(uint64_t)val);
			// sqlrelay's result sets are read-only
			if (val!=SQL_CONCUR_READ_ONLY) {
				SQLR_StmtSetOptionValueChangedError(stmt);
				return SQL_SUCCESS_WITH_INFO;
			}
			return SQL_SUCCESS;
			}
		//case SQL_ATTR_KEYSET_SIZE:
		case SQL_KEYSET_SIZE:
			debugPrintf("  attribute: "
					"SQL_ATTR_KEYSET_SIZE/"
					"SQL_KEYSET_SIZE (stub)\n");
			debugPrintf("  val: %lld\n",(uint64_t)value);
			stmt->attrkeysetsize=(SQLULEN)(uint64_t)value;
			return SQL_SUCCESS;
		case SQL_ROWSET_SIZE:
			{
			SQLULEN	val=(SQLULEN)(uint64_t)value;
			debugPrintf("  attribute: SQL_ROWSET_SIZE: "
						"%lld\n",(uint64_t)val);
			// don't allow this to be set to "fetch all rows"
			if (!val) {
				val=1;
			}
			stmt->rowsetsize=val;
			return SQL_SUCCESS;
			}
		//case SQL_ATTR_SIMULATE_CURSOR:
		case SQL_SIMULATE_CURSOR:
			{
			SQLULEN	val=(SQLULEN)(uint64_t)value;
			debugPrintf("  attribute: "
					"SQL_ATTR_SIMULATE_CURSOR/"
					"SQL_SIMULATE_CURSOR: "
						"%lld\n",(uint64_t)val);
			// sqlrelay doesn't implement positioned updates,
			// so it can't make uniqueness guarantees
			if (val!=SQL_SC_NON_UNIQUE) {
				SQLR_StmtSetOptionValueChangedError(stmt);
				return SQL_SUCCESS_WITH_INFO;
			}
			return SQL_SUCCESS;
			}
		//case SQL_ATTR_RETRIEVE_DATA:
		case SQL_RETRIEVE_DATA:
			debugPrintf("  attribute: "
					"SQL_ATTR_RETRIEVE_DATA/"
					"SQL_RETRIEVE_DATA (stub)\n");
			debugPrintf("  val: %lld\n",(uint64_t)value);
			stmt->attrretrievedata=(SQLULEN)(uint64_t)value;
			return SQL_SUCCESS;
		//case SQL_ATTR_USE_BOOKMARKS:
		case SQL_USE_BOOKMARKS:
			{
			SQLULEN	val=(SQLULEN)(uint64_t)value;
			debugPrintf("  attribute: "
					"SQL_ATTR_USE_BOOKMARKS/"
					"SQL_USE_BOOKMARKS: "
						"%lld\n",(uint64_t)val);
			// sqlrelay doesn't support bookmarks
			if (val!=SQL_UB_OFF) {
				SQLR_StmtSetOptionValueChangedError(stmt);
				return SQL_SUCCESS_WITH_INFO;
			}
			return SQL_SUCCESS;
			}
		case SQL_GET_BOOKMARK:
			debugPrintf("  attribute: SQL_GET_BOOKMARK\n");
			// sqlrelay doesn't support bookmarks
			SQLR_StmtSetOptionalFeatureNotImplementedError(stmt);
			return SQL_ERROR;
		//case SQL_ATTR_ROW_NUMBER:
		case SQL_ROW_NUMBER:
			debugPrintf("  attribute: "
					"SQL_ATTR_ROW_NUMBER/"
					"SQL_ROW_NUMBER\n");
			// read-only
			SQLR_StmtSetInvalidAttributeError(stmt);
			return SQL_ERROR;
		#if (ODBCVER >= 0x0300)
		case SQL_ATTR_METADATA_ID:
			{
			SQLULEN	val=(SQLULEN)(uint64_t)value;
			debugPrintf("  attribute: "
					"SQL_ATTR_METADATA_ID: "
						"%lld\n",(uint64_t)val);
			// sqlrelay's catalog functions always pattern-match,
			// so SQL_TRUE (treat args as quoted identifiers) isn't
			// implementable
			if (val==SQL_TRUE) {
				SQLR_StmtSetOptionValueChangedError(stmt);
				return SQL_SUCCESS_WITH_INFO;
			}
			return SQL_SUCCESS;
			}
		case SQL_ATTR_ENABLE_AUTO_IPD:
			debugPrintf("  attribute: "
					"SQL_ATTR_ENABLE_AUTO_IPD (stub)\n");
			debugPrintf("  val: %lld\n",(uint64_t)value);
			stmt->attrenableautoipd=(SQLULEN)(uint64_t)value;
			return SQL_SUCCESS;
		case SQL_ATTR_FETCH_BOOKMARK_PTR:
			debugPrintf("  attribute: "
					"SQL_ATTR_FETCH_BOOKMARK_PTR\n");
			debugPrintf("  val: %p\n",(SQLPOINTER)value);
			// sqlrelay doesn't support bookmarks
			// (clearing one is harmless, but setting one fails)
			if (!value) {
				return SQL_SUCCESS;
			}
			SQLR_StmtSetOptionalFeatureNotImplementedError(stmt);
			return SQL_ERROR;
		case SQL_ATTR_PARAM_BIND_OFFSET_PTR:
			{
			stmt->parambindoffsetptr=(SQLULEN *)value;
			debugPrintf("  attribute: "
					"SQL_ATTR_PARAM_BIND_OFFSET_PTR: "
					"0x%08x\n",
					stmt->parambindoffsetptr);
			return SQL_SUCCESS;
			}
		case SQL_ATTR_PARAM_BIND_TYPE:
			{
			SQLULEN	val=(SQLULEN)(uint64_t)value;
			debugPrintf("  attribute: SQL_ATTR_PARAM_BIND_TYPE: "
							"%lld\n",(uint64_t)val);
			// 0 means bind by column, anything
			// else is a row-wise binding stride
			stmt->parambindtype=val;
			return SQL_SUCCESS;
			}
		case SQL_ATTR_PARAM_OPERATION_PTR:
			debugPrintf("  attribute: "
					"SQL_ATTR_PARAM_OPERATION_PTR (stub)\n");
			stmt->paramoperationptr=(SQLUSMALLINT *)value;
			return SQL_SUCCESS;
		case SQL_ATTR_PARAM_STATUS_PTR:
			debugPrintf("  attribute: "
					"SQL_ATTR_PARAM_STATUS_PTR\n");
			stmt->paramstatusptr=(SQLUSMALLINT *)value;
			return SQL_SUCCESS;
		case SQL_ATTR_PARAMS_PROCESSED_PTR:
			{
			stmt->paramsprocessed=(SQLULEN *)value;
			debugPrintf("  attribute: "
					"SQL_ATTR_PARAMS_PROCESSED_PTR: "
					"0x%08x\n",stmt->paramsprocessed);
			return SQL_SUCCESS;
			}
		case SQL_ATTR_PARAMSET_SIZE:
			{
			SQLULEN	val=(SQLULEN)(uint64_t)value;
			debugPrintf("  attribute: SQL_ATTR_PARAMSET_SIZE: "
					"%lld\n",(uint64_t)val);
			stmt->paramsetsize=(val)?val:1;
			return SQL_SUCCESS;
			}
		case SQL_ATTR_ROW_BIND_OFFSET_PTR:
			debugPrintf("  attribute: "
					"SQL_ATTR_ROW_BIND_OFFSET_PTR (stub)\n");
			stmt->rowbindoffsetptr=(SQLULEN *)value;
			return SQL_SUCCESS;
		case SQL_ATTR_ROW_OPERATION_PTR:
			debugPrintf("  attribute: "
					"SQL_ATTR_ROW_OPERATION_PTR (stub)\n");
			stmt->rowoperationptr=(SQLUSMALLINT *)value;
			return SQL_SUCCESS;
		case SQL_ATTR_ROW_STATUS_PTR:
			debugPrintf("  attribute: SQL_ATTR_ROW_STATUS_PTR\n");
			stmt->rowstatusptr=(SQLUSMALLINT *)value;
			return SQL_SUCCESS;
		case SQL_ATTR_ROWS_FETCHED_PTR:
			debugPrintf("  attribute: SQL_ATTR_ROWS_FETCHED_PTR\n");
			stmt->rowsfetchedptr=(SQLROWSETSIZE *)value;
			return SQL_SUCCESS;
		case SQL_ATTR_ROW_ARRAY_SIZE:
			{
			SQLULEN val=(SQLULEN)(uint64_t)value;
			debugPrintf("  attribute: SQL_ATTR_ROW_ARRAY_SIZE: "
						"%lld\n",(uint64_t)val);
			// don't allow this to be set to "fetch all rows"
			if (!val) {
				val=1;
			}
			stmt->rowarraysize=val;
			return SQL_SUCCESS;
			}
		#endif
		#if (ODBCVER < 0x0300)
		case SQL_STMT_OPT_MAX:
		case SQL_STMT_OPT_MIN:
			// these are sentinel constants marking the range of
			// stmt-option ids, not real attributes
			debugPrintf("  invalid attribute: %d\n",attribute);
			SQLR_StmtSetInvalidAttributeError(stmt);
			return SQL_ERROR;
		#endif
		default:
			return SQL_ERROR;
	}
}

SQLRETURN SQL_API SQLSetStmtAttr(SQLHSTMT statementhandle,
					SQLINTEGER attribute,
					SQLPOINTER value,
					SQLINTEGER stringlength) {
	debugFunction();
	return SQLR_SQLSetStmtAttr(statementhandle,attribute,
						value,stringlength);
}

SQLRETURN SQL_API SQLSetStmtOption(SQLHSTMT statementhandle,
					SQLUSMALLINT option,
					SQLULEN value) {
	debugFunction();
	return SQLR_SQLSetStmtAttr(statementhandle,option,
						(SQLPOINTER)value,0);
}

SQLRETURN SQL_API SQLSpecialColumns(SQLHSTMT statementhandle,
					SQLUSMALLINT IdentifierType,
					SQLCHAR *CatalogName,
					SQLSMALLINT NameLength1,
					SQLCHAR *SchemaName,
					SQLSMALLINT NameLength2,
					SQLCHAR *TableName,
					SQLSMALLINT NameLength3,
					SQLUSMALLINT Scope,
					SQLUSMALLINT Nullable) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// not supported
	SQLR_StmtSetDriverDoesNotSupportError(stmt);

	return SQL_ERROR;
}

SQLRETURN SQL_API SQLStatistics(SQLHSTMT statementhandle,
					SQLCHAR *catalogname,
					SQLSMALLINT namelength1,
					SQLCHAR *schemaname,
					SQLSMALLINT namelength2,
					SQLCHAR *tablename,
					SQLSMALLINT namelength3,
					SQLUSMALLINT unique,
					SQLUSMALLINT reserved) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// FIXME: this code treats xxxname as a search pattern in all cases
	// xxxname is a case-insensitive search pattern if:
	// * SQL_ODBC_VERSION is SQL_OV_ODBC3
	// * SQL_ATTR_METADATA_ID is SQL_FALSE
	// otherwise it's a case-insensitive literal

	stringbuffer	table;
	SQLR_BuildObjectName(&table,catalogname,namelength1,
					schemaname,namelength2,
					tablename,namelength3);

	const char	*uniqueness=NULL;
	switch (unique) {
		case SQL_INDEX_UNIQUE:
			uniqueness="unique";
			break;
		case SQL_INDEX_ALL:
			uniqueness="all";
			break;
		default:
			SQLR_STMTSetError(stmt,
			"Uniqueness option type out of range",0,"HY100");
	}

	const char	*accuracy=NULL;
	switch (reserved) {
		case SQL_ENSURE:
			accuracy="ensure";
			break;
		case SQL_QUICK:
			accuracy="quick";
			break;
		default:
			SQLR_STMTSetError(stmt,
			"Accuracy option type out of range",0,"HY101");
	}

	char	*qualifier;
	charstring::printf(&qualifier,"%s:%s",uniqueness,accuracy);

	debugPrintf("  table: %s\n",table.getString());
	debugPrintf("  qualifier: %s\n",(qualifier)?qualifier:"");

	// reinit row indices
	stmt->currentfetchrow=0;
	stmt->currentstartrow=0;
	stmt->currentgetdatarow=0;

	// clear the error
	SQLR_STMTClearError(stmt);

	SQLRETURN	retval=
		(stmt->cur->getKeyAndIndexList(table.getString(),qualifier,
						SQLRCLIENTLISTFORMAT_ODBC))?
						SQL_SUCCESS:SQL_ERROR;
	delete[] qualifier;

	// the statement has been executed
	stmt->executed=true;
	stmt->nodata=false;

	debugPrintf("  %s\n",(retval==SQL_SUCCESS)?"success":"error");

	// handle errors
	if (retval!=SQL_SUCCESS) {
		SQLR_STMTSetError(stmt,stmt->cur->errorMessage(),
					stmt->cur->errorNumber(),
					stmt->cur->errorSqlState());
	}
	return retval;
}

SQLRETURN SQL_API SQLTables(SQLHSTMT statementhandle,
					SQLCHAR *catalogname,
					SQLSMALLINT namelength1,
					SQLCHAR *schemaname,
					SQLSMALLINT namelength2,
					SQLCHAR *tablename,
					SQLSMALLINT namelength3,
					SQLCHAR *tabletype,
					SQLSMALLINT namelength4) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// reinit row indices
	stmt->currentfetchrow=0;
	stmt->currentstartrow=0;
	stmt->currentgetdatarow=0;

	// clear the error
	SQLR_STMTClearError(stmt);

	// normalize the names
	if (namelength1==SQL_NTS) {
		namelength1=charstring::getLength((const char *)catalogname);
	}
	if (namelength2==SQL_NTS) {
		namelength2=charstring::getLength((const char *)schemaname);
	}
	if (namelength3==SQL_NTS) {
		namelength3=charstring::getLength((const char *)tablename);
	}
	if (namelength4==SQL_NTS) {
		namelength4=charstring::getLength((const char *)tabletype);
	}
	char	*catname=charstring::duplicate((char *)catalogname,namelength1);
	char	*schname=charstring::duplicate((char *)schemaname,namelength2);
	char	*tblname=charstring::duplicate((char *)tablename,namelength3);
	char	*tbltype=charstring::duplicate((char *)tabletype,namelength4);

	debugPrintf("  for catalog=%s schema=%s table=%s tabletype=%s\n",
					catname,schname,tblname,tbltype);


	// FIXME: this code treats xxxname as a search pattern in all cases
	// xxxname should be a case-insensitive search pattern if:
	// * SQL_ODBC_VERSION is SQL_OV_ODBC3
	// * SQL_ATTR_METADATA_ID is SQL_FALSE
	// otherwise it should be a case-insensitive literal

	SQLRETURN	retval=SQL_ERROR;
	if (!charstring::compare(catname,SQL_ALL_CATALOGS) &&
				charstring::isNullOrEmpty(schname) &&
				charstring::isNullOrEmpty(tblname) &&
				charstring::isNullOrEmpty(tbltype)) {

		debugPrintf("  getting database list...\n");

		retval=
		(stmt->cur->getCatalogList(NULL,SQLRCLIENTLISTFORMAT_ODBC))?
							SQL_SUCCESS:SQL_ERROR;

	} else if (!charstring::compare(schname,SQL_ALL_SCHEMAS) &&
				charstring::isNullOrEmpty(catname) &&
				charstring::isNullOrEmpty(tblname) &&
				charstring::isNullOrEmpty(tbltype)) {

		debugPrintf("  getting schema list...\n");

		retval=
		(stmt->cur->getSchemaList(NULL,SQLRCLIENTLISTFORMAT_ODBC))?
							SQL_SUCCESS:SQL_ERROR;

	} else if (!charstring::compare(tbltype,SQL_ALL_TABLE_TYPES) &&
				charstring::isNullOrEmpty(catname) &&
				charstring::isNullOrEmpty(schname) &&
				charstring::isNullOrEmpty(tblname)) {

		debugPrintf("  getting table type list...\n");

		retval=
		(stmt->cur->getTableTypeList(SQLRCLIENTLISTFORMAT_ODBC))?
							SQL_SUCCESS:SQL_ERROR;

	} else {

		const char	*tables=NULL;

		// If tblname was empty or %, then leave "tables" NULL.
		// Otherwise concatenate catalog/schema's until it's in one
		// of the following formats:
		// * table
		// * schema.table
		// * catalog.schema.table
		// If tblname already contains a . then just use it as-is.
		if (!charstring::contains(tblname,'.')) {

			stringbuffer	tblnamestr;
			if (!charstring::isNullOrEmpty(catname)) {
				tblnamestr.append(catname)->append('.');
			}
			if (!charstring::isNullOrEmpty(schname)) {
				tblnamestr.append(schname)->append('.');
			} else if (tblnamestr.getSize()) {
				tblnamestr.append("%.");
			}
			if (!charstring::isNullOrEmpty(tblname)) {
				tblnamestr.append(tblname);
			} else {
				tblnamestr.append('%');
			}
			delete[] tblname;
			tblname=tblnamestr.detachString();
		}
		tables=tblname;

		debugPrintf("  getting table list...\n");
		debugPrintf("  tables: %s\n",(tables)?tables:"");

		uint16_t	objecttypes=0;
		if (charstring::contains(tbltype,"TABLE")) {
			objecttypes|=DB_OBJECT_TABLE;
		}
		if (charstring::contains(tbltype,"VIEW")) {
			objecttypes|=DB_OBJECT_VIEW;
		}
		if (charstring::contains(tbltype,"ALIAS")) {
			objecttypes|=DB_OBJECT_ALIAS;
		}
		if (charstring::contains(tbltype,"SYNONYM")) {
			objecttypes|=DB_OBJECT_SYNONYM;
		}

		// get the table list
		// FIXME: this list should also be restricted to the
		// specified table type
		retval=
		(stmt->cur->getTableList(tables,
					SQLRCLIENTLISTFORMAT_ODBC,
					objecttypes))?
					SQL_SUCCESS:SQL_ERROR;
	}

	delete[] catname;
	delete[] schname;
	delete[] tblname;
	delete[] tbltype;

	// the statement has been executed
	stmt->executed=true;
	stmt->nodata=false;

	debugPrintf("  %s\n",(retval==SQL_SUCCESS)?"success":"error");

	// handle errors
	if (retval!=SQL_SUCCESS) {
		SQLR_STMTSetError(stmt,stmt->cur->errorMessage(),
					stmt->cur->errorNumber(),
					stmt->cur->errorSqlState());
	}
	return retval;
}

static SQLRETURN SQLR_SQLEndTran(SQLSMALLINT handletype,
					SQLHANDLE handle,
					SQLSMALLINT completiontype);

SQLRETURN SQL_API SQLTransact(SQLHENV environmenthandle,
					SQLHDBC connectionhandle,
					SQLUSMALLINT completiontype) {
	debugFunction();
	if (connectionhandle) {
		return SQLR_SQLEndTran(SQL_HANDLE_DBC,
					connectionhandle,
					completiontype);
	} else if (environmenthandle) {
		return SQLR_SQLEndTran(SQL_HANDLE_ENV,
					environmenthandle,
					completiontype);
	} else {
		debugPrintf("  no valid handle\n");
		return SQL_INVALID_HANDLE;
	}
}

SQLRETURN SQL_API SQLDriverConnect(SQLHDBC hdbc,
					SQLHWND hwnd,
					SQLCHAR *szconnstrin,
					SQLSMALLINT cbconnstrin,
					SQLCHAR *szconnstrout,
					SQLSMALLINT cbconnstroutmax,
					SQLSMALLINT *pcbconnstrout,
					SQLUSMALLINT fdrivercompletion) {
	debugFunction();

	CONN	*conn=(CONN *)hdbc;
	if (hdbc==SQL_NULL_HANDLE || !conn) {
		debugPrintf("  NULL conn handle\n");
		return SQL_INVALID_HANDLE;
	}

	// the connect string may not be null terminated, so make a copy that is
	if (cbconnstrin==SQL_NTS) {
		cbconnstrin=charstring::getLength((const char *)szconnstrin);
	}
	char	*nulltermconnstr=charstring::duplicate(
					(const char *)szconnstrin,
					cbconnstrin);
	debugPrintf("  connectstring: %s\n",nulltermconnstr);

	// parse out DSN, UID/User and PWD/Password from the connect string
	parameterstring	pstr;
	pstr.parse(nulltermconnstr);
	const char	*dsn=pstr.getValue("DSN");
	if (charstring::isNullOrEmpty(dsn)) {
		dsn=pstr.getValue("dsn");
	}
	const char	*uid=pstr.getValue("UID");
	if (charstring::isNullOrEmpty(uid)) {
		uid=pstr.getValue("uid");
	}
	if (charstring::isNullOrEmpty(uid)) {
		uid=pstr.getValue("User");
	}
	const char	*pwd=pstr.getValue("PWD");
	if (charstring::isNullOrEmpty(pwd)) {
		pwd=pstr.getValue("pwd");
	}
	if (charstring::isNullOrEmpty(pwd)) {
		pwd=pstr.getValue("Password");
	}

	debugPrintf("  dsn: %s\n",dsn);
	debugPrintf("  uid: %s\n",uid);
	debugPrintf("  pwd: %s\n",pwd);

	// for now, don't do any prompting...
	switch (fdrivercompletion) {
		case SQL_DRIVER_PROMPT:
			debugPrintf("  fbdrivercompletion: "
					"SQL_DRIVER_PROMPT\n");
			break;
		case SQL_DRIVER_COMPLETE:
			debugPrintf("  fbdrivercompletion: "
					"SQL_DRIVER_COMPLETE\n");
			break;
		case SQL_DRIVER_COMPLETE_REQUIRED:
			debugPrintf("  fbdrivercompletion: "
					"SQL_DRIVER_COMPLETE_REQUIRED\n");
			break;
		case SQL_DRIVER_NOPROMPT:
			debugPrintf("  fbdrivercompletion: "
					"SQL_DRIVER_NOPROMPT\n");
			break;
	}

	// output the updated connect string
	// (cbconnstrin was normalized to the actual length above)
	if (pcbconnstrout) {
		*pcbconnstrout=cbconnstrin;
	}
	if (szconnstrout && cbconnstroutmax>0) {
		// make sure to include the null-terminator
		charstring::safeCopy((char *)szconnstrout,
					cbconnstroutmax,
					nulltermconnstr,cbconnstrin+1);
		// make sure to null-terminate
		// (even if data has to be truncated)
		szconnstrout[cbconnstroutmax-1]='\0';
	}

	// clean up
	delete[] nulltermconnstr;

	// build the DSN if it wasn't explicitly provided
	stringbuffer	dsnstr;
	if (charstring::isNullOrEmpty(dsn)) {
		
		// exclude User/Password, we ought to have gotten them earlier
		const char	*names[]={
			"Server",
			"Port",
			"Socket",
			"Retry Time",
			"Tries",
			"Enable Kerberos",
			"Kerberos Service",
			"Kerberos Mech",
			"Kerberos Flags",
			"Enable TLS",
			"TLS Version",
			"TLS Certificate",
			"TLS Certificate Password",
			"TLS Ciphers",
			"TLS Validation",
			"TLS Certificate Authority",
			"TLS Depth",
			"Database",
			"Debug",
			"Column Name Case",
			"Result Set Buffer Size",
			"Don't Get Column Info",
			"Nulls As Nulls",
			"Lazy Connect",
			"Auto Commit",
			"Map DateTime To Date",
			"Map Date To TimeStamp",
			"Map NewDate To TimeStamp",
			"Bind Variable Delimiters",
			NULL
		};

		for (const char **name=names; *name; name++) {
			const char	*val=pstr.getValue(*name);
			if (!charstring::isNullOrEmpty(val)) {
				dsnstr.append(*name);
				dsnstr.append('=');
				dsnstr.append(val);
				dsnstr.append(';');
			}
		}
		dsn=dsnstr.getString();
	}

	// the connect string must include a valid dsn or server parameter
	if (charstring::isNullOrEmpty(dsn)) {
		if (charstring::isNullOrEmpty(pstr.getValue("Server"))) {
			return SQL_ERROR;
		} else {
			dsn="SQLRELAY_DEFAULT";
		}
	}

	// connect
	return SQLR_SQLConnect(hdbc,
				&pstr,
				(SQLCHAR *)dsn,
				charstring::getLength(dsn),
				(SQLCHAR *)uid,
				charstring::getLength(uid),
				(SQLCHAR *)pwd,
				charstring::getLength(pwd));
}

SQLRETURN SQL_API SQLBulkOperations(SQLHSTMT statementhandle,
					SQLSMALLINT Operation) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// not supported
	SQLR_StmtSetDriverDoesNotSupportError(stmt);

	return SQL_ERROR;
}

SQLRETURN SQL_API SQLColAttributes(SQLHSTMT statementhandle,
					SQLUSMALLINT icol,
					SQLUSMALLINT fdesctype,
					SQLPOINTER rgbdesc,
					SQLSMALLINT cbdescmax,
					SQLSMALLINT *pcbdesc,
					SQLLEN *pfdesc) {
	debugFunction();
	return SQLR_SQLColAttribute(statementhandle,
					icol,
					fdesctype,
					rgbdesc,
					cbdescmax,
					pcbdesc,
					(NUMERICATTRIBUTETYPE)pfdesc);
}

SQLRETURN SQL_API SQLColumnPrivileges(SQLHSTMT statementhandle,
					SQLCHAR *szCatalogName,
					SQLSMALLINT cbCatalogName,
					SQLCHAR *szSchemaName,
					SQLSMALLINT cbSchemaName,
					SQLCHAR *szTableName,
					SQLSMALLINT cbTableName,
					SQLCHAR *szColumnName,
					SQLSMALLINT cbColumnName) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// not supported
	SQLR_StmtSetDriverDoesNotSupportError(stmt);

	return SQL_ERROR;
}

SQLRETURN SQL_API SQLDescribeParam(SQLHSTMT statementhandle,
					SQLUSMALLINT ipar,
					SQLSMALLINT *pfSqlType,
					SQLULEN *pcbParamDef,
					SQLSMALLINT *pibScale,
					SQLSMALLINT *pfNullable) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// not supported
	SQLR_StmtSetDriverDoesNotSupportError(stmt);

	return SQL_ERROR;
}

#ifdef HAVE_SQLEXTENDEDFETCH_LEN
SQLRETURN SQL_API SQLExtendedFetch(SQLHSTMT statementhandle,
					SQLUSMALLINT fetchorientation,
					SQLLEN fetchoffset,
					SQLULEN *pcrow,
					SQLUSMALLINT *rgfrowstatus) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	return SQLR_Fetch(statementhandle,
				pcrow,
				rgfrowstatus,
				stmt->rowsetsize);
}
#else
SQLRETURN SQL_API SQLExtendedFetch(SQLHSTMT statementhandle,
					SQLUSMALLINT fetchorientation,
					SQLROWOFFSET fetchoffset,
					SQLROWSETSIZE *pcrow,
					SQLUSMALLINT *rgfrowstatus) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	SQLULEN	localpcrow=0;
	SQLRETURN	retval=SQLR_Fetch(statementhandle,
						&localpcrow,
						rgfrowstatus,
						stmt->rowsetsize);
	if (pcrow) {
		*pcrow=localpcrow;
	}
	return retval;
}
#endif

SQLRETURN SQL_API SQLForeignKeys(SQLHSTMT statementhandle,
					SQLCHAR *szPkCatalogName,
					SQLSMALLINT cbPkCatalogName,
					SQLCHAR *szPkSchemaName,
					SQLSMALLINT cbPkSchemaName,
					SQLCHAR *szPkTableName,
					SQLSMALLINT cbPkTableName,
					SQLCHAR *szFkCatalogName,
					SQLSMALLINT cbFkCatalogName,
					SQLCHAR *szFkSchemaName,
					SQLSMALLINT cbFkSchemaName,
					SQLCHAR *szFkTableName,
					SQLSMALLINT cbFkTableName) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// not supported
	SQLR_StmtSetDriverDoesNotSupportError(stmt);

	return SQL_ERROR;
}

SQLRETURN SQL_API SQLMoreResults(SQLHSTMT statementhandle) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// move on to the next result set
	if (!stmt->cur->nextResultSet()) {
		return SQL_NO_DATA_FOUND;
	}

	// reinit row indices
	stmt->currentfetchrow=0;
	stmt->currentstartrow=0;
	stmt->currentgetdatarow=0;

	// reset nodata
	stmt->nodata=false;

	return SQL_SUCCESS;
}

SQLRETURN SQL_API SQLNativeSql(SQLHDBC hdbc,
					SQLCHAR *szSqlStrIn,
					SQLINTEGER cbSqlStrIn,
					SQLCHAR *szSqlStr,
					SQLINTEGER cbSqlStrMax,
					SQLINTEGER *pcbSqlStr) {
	debugFunction();
	// not supported
	return SQL_ERROR;
}

SQLRETURN SQL_API SQLNumParams(SQLHSTMT statementhandle,
					SQLSMALLINT *pcpar) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	*pcpar=stmt->cur->countBindVariables();

	return SQL_SUCCESS;
}

static SQLRETURN SQLR_SQLSetStmtAttr(SQLHSTMT statementhandle,
					SQLINTEGER attribute,
					SQLPOINTER value,
					SQLINTEGER stringlength);


#ifdef HAVE_SQLPARAMOPTIONS_ULEN
SQLRETURN SQL_API SQLParamOptions(SQLHSTMT statementhandle,
					SQLULEN crow,
					SQLULEN *pirow) {
#else
SQLRETURN SQL_API SQLParamOptions(SQLHSTMT statementhandle,
					SQLUINTEGER crow,
					SQLUINTEGER *pirow) {
#endif
	debugFunction();
	return (SQLR_SQLSetStmtAttr(statementhandle,
				SQL_ATTR_PARAMSET_SIZE,
				(SQLPOINTER)crow,0)==SQL_SUCCESS &&
		SQLR_SQLSetStmtAttr(statementhandle,
				SQL_ATTR_PARAMS_PROCESSED_PTR,
				(SQLPOINTER)pirow,0)==SQL_SUCCESS)?
				SQL_SUCCESS:SQL_ERROR;
}

SQLRETURN SQL_API SQLPrimaryKeys(SQLHSTMT statementhandle,
					SQLCHAR *catalogname,
					SQLSMALLINT namelength1,
					SQLCHAR *schemaname,
					SQLSMALLINT namelength2,
					SQLCHAR *tablename,
					SQLSMALLINT namelength3) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// FIXME: this code treats xxxname as a search pattern in all cases
	// xxxname is a case-insensitive search pattern if:
	// * SQL_ODBC_VERSION is SQL_OV_ODBC3
	// * SQL_ATTR_METADATA_ID is SQL_FALSE
	// otherwise it's a case-insensitive literal

	stringbuffer	table;
	SQLR_BuildObjectName(&table,catalogname,namelength1,
					schemaname,namelength2,
					tablename,namelength3);

	debugPrintf("  table: %s\n",table.getString());

	// reinit row indices
	stmt->currentfetchrow=0;
	stmt->currentstartrow=0;
	stmt->currentgetdatarow=0;

	// clear the error
	SQLR_STMTClearError(stmt);

	SQLRETURN	retval=
		(stmt->cur->getPrimaryKeysList(table.getString(),NULL,
						SQLRCLIENTLISTFORMAT_ODBC))?
						SQL_SUCCESS:SQL_ERROR;

	// the statement has been executed
	stmt->executed=true;
	stmt->nodata=false;

	debugPrintf("  %s\n",(retval==SQL_SUCCESS)?"success":"error");

	// handle errors
	if (retval!=SQL_SUCCESS) {
		SQLR_STMTSetError(stmt,stmt->cur->errorMessage(),
					stmt->cur->errorNumber(),
					stmt->cur->errorSqlState());
	}
	return retval;
}

SQLRETURN SQL_API SQLProcedureColumns(SQLHSTMT statementhandle,
					SQLCHAR *catalogname,
					SQLSMALLINT namelength1,
					SQLCHAR *schemaname,
					SQLSMALLINT namelength2,
					SQLCHAR *procedurename,
					SQLSMALLINT namelength3,
					SQLCHAR *columnname,
					SQLSMALLINT namelength4) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// FIXME: this code treats xxxname as a search pattern in all cases
	// xxxname is a case-insensitive search pattern if:
	// * SQL_ODBC_VERSION is SQL_OV_ODBC3
	// * SQL_ATTR_METADATA_ID is SQL_FALSE
	// otherwise it's a case-insensitive literal

	stringbuffer	procedure;
	SQLR_BuildObjectName(&procedure,catalogname,namelength1,
					schemaname,namelength2,
					procedurename,namelength3);

	if (namelength4==SQL_NTS) {
		namelength4=charstring::getLength((const char *)columnname);
	}
	char	*parameters=charstring::duplicate(
				(const char *)columnname,namelength4);
	if (!charstring::compare(parameters,"%")) {
		delete[] parameters;
		parameters=NULL;
	}

	debugPrintf("  procedure: %s\n",procedure.getString());
	debugPrintf("  parameters: %s\n",(parameters)?parameters:"");

	// reinit row indices
	stmt->currentfetchrow=0;
	stmt->currentstartrow=0;
	stmt->currentgetdatarow=0;

	// clear the error
	SQLR_STMTClearError(stmt);

	SQLRETURN	retval=
		(stmt->cur->getProcedureParameterList(
					procedure.getString(),parameters,
					SQLRCLIENTLISTFORMAT_ODBC))?
					SQL_SUCCESS:SQL_ERROR;
	delete[] parameters;

	// the statement has been executed
	stmt->executed=true;
	stmt->nodata=false;

	debugPrintf("  %s\n",(retval==SQL_SUCCESS)?"success":"error");

	// handle errors
	if (retval!=SQL_SUCCESS) {
		SQLR_STMTSetError(stmt,stmt->cur->errorMessage(),
					stmt->cur->errorNumber(),
					stmt->cur->errorSqlState());
	}
	return retval;
}

SQLRETURN SQL_API SQLProcedures(SQLHSTMT statementhandle,
					SQLCHAR *catalogname,
					SQLSMALLINT namelength1,
					SQLCHAR *schemaname,
					SQLSMALLINT namelength2,
					SQLCHAR *procname,
					SQLSMALLINT namelength3) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// normalize the names
	if (namelength1==SQL_NTS) {
		namelength1=charstring::getLength((const char *)catalogname);
	}
	if (namelength2==SQL_NTS) {
		namelength2=charstring::getLength((const char *)schemaname);
	}
	if (namelength3==SQL_NTS) {
		namelength3=charstring::getLength((const char *)procname);
	}
	char	*catname=charstring::duplicate((char *)catalogname,namelength1);
	char	*schname=charstring::duplicate((char *)schemaname,namelength2);
	char	*prcname=charstring::duplicate((char *)procname,namelength3);

	debugPrintf("  for catalog=%s schema=%s procedure=%s\n",
						catname,schname,prcname);


	// FIXME: this code treats xxxname as a search pattern in all cases
	// xxxname should be a case-insensitive search pattern if:
	// * SQL_ODBC_VERSION is SQL_OV_ODBC3
	// * SQL_ATTR_METADATA_ID is SQL_FALSE
	// otherwise it should be a case-insensitive literal

	SQLRETURN	retval=SQL_ERROR;

	const char	*procedures=prcname;
	if (!charstring::compare(procedures,"%")) {
		procedures=NULL;
	}

	debugPrintf("  getting procedure list...\n");
	debugPrintf("  procedures: %s\n",(procedures)?procedures:"");

	// FIXME: this list should also be restricted to the
	// specified catalog, schema, and procedure type

	// reinit row indices
	stmt->currentfetchrow=0;
	stmt->currentstartrow=0;
	stmt->currentgetdatarow=0;

	// clear the error
	SQLR_STMTClearError(stmt);

	retval=(stmt->cur->getProcedureList(procedures,
						SQLRCLIENTLISTFORMAT_ODBC))?
						SQL_SUCCESS:SQL_ERROR;

	delete[] catname;
	delete[] schname;
	delete[] prcname;

	// the statement has been executed
	stmt->executed=true;
	stmt->nodata=false;

	debugPrintf("  %s\n",(retval==SQL_SUCCESS)?"success":"error");

	// handle errors
	if (retval!=SQL_SUCCESS) {
		SQLR_STMTSetError(stmt,stmt->cur->errorMessage(),
					stmt->cur->errorNumber(),
					stmt->cur->errorSqlState());
	}
	return retval;
}

static SQLRETURN SQLR_SQLSetPos(SQLHSTMT statementhandle,
					SQLSETPOSIROW irow,
					SQLUSMALLINT foption,
					SQLUSMALLINT flock) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	if (foption==SQL_POSITION) {
		if (!irow) {
			irow=1;
		}
		stmt->currentgetdatarow=stmt->currentstartrow+irow-1;
		debugPrintf("  currentgetdatarow=%lld\n",
				stmt->currentgetdatarow);
		return SQL_SUCCESS;
	}

	SQLR_StmtSetDriverDoesNotSupportError(stmt);
	return SQL_ERROR;
}

SQLRETURN SQL_API SQLSetPos(SQLHSTMT statementhandle,
					SQLSETPOSIROW irow,
					SQLUSMALLINT foption,
					SQLUSMALLINT flock) {
	return SQLR_SQLSetPos(statementhandle,irow,foption,flock);
}

SQLRETURN SQL_API SQLTablePrivileges(SQLHSTMT statementhandle,
					SQLCHAR *szCatalogName,
					SQLSMALLINT cbCatalogName,
					SQLCHAR *szSchemaName,
					SQLSMALLINT cbSchemaName,
					SQLCHAR *szTableName,
					SQLSMALLINT cbTableName) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	// not supported
	SQLR_StmtSetDriverDoesNotSupportError(stmt);

	return SQL_ERROR;
}

static const char *SQLR_BuildNumeric(STMT *stmt,
					int32_t parameternumber,
					SQL_NUMERIC_STRUCT *ns) {
	debugFunction();

	// The value is an unsigned, little-endian, scaled integer of
	// SQL_MAX_NUMERIC_LEN bytes, so 10.001 with a scale of 4 is 100010,
	// or "AA 86 01 00 ... 00".  It can be wider than 64 bits, so the
	// digits come from long division of the whole array by 10.
	unsigned char	val[SQL_MAX_NUMERIC_LEN];
	bytestring::copy(val,ns->val,SQL_MAX_NUMERIC_LEN);

	// get the digits, least significant first
	char		digits[SQL_MAX_NUMERIC_LEN*3];
	uint16_t	digitcount=0;
	bool		remaining=true;
	while (remaining) {
		uint16_t	remainder=0;
		remaining=false;
		for (int16_t i=SQL_MAX_NUMERIC_LEN-1; i>=0; i--) {
			uint16_t	current=(remainder<<8)|val[i];
			val[i]=current/10;
			remainder=current%10;
			if (val[i]) {
				remaining=true;
			}
		}
		digits[digitcount++]=remainder+'0';
	}
	bool	iszero=(digitcount==1 && digits[0]=='0');

	// pad to at least one digit left of the decimal point
	int16_t		scale=ns->scale;
	uint16_t	padded=digitcount;
	if (scale>0 && padded<scale+1) {
		padded=scale+1;
	}

	// a negative scale means trailing zeros
	uint16_t	zeros=(scale<0 && !iszero)?-scale:0;

	// sign 1 is positive, 0 is negative
	bool	negative=(!ns->sign && !iszero);

	// build up the string
	char	*string=new char[negative+padded+(scale>0)+zeros+1];
	char	*ptr=string;
	if (negative) {
		*ptr++='-';
	}
	for (uint16_t i=padded; i>0; i--) {
		if (scale>0 && i==scale) {
			*ptr++='.';
		}
		*ptr++=(i>digitcount)?'0':digits[i-1];
	}
	for (uint16_t i=0; i<zeros; i++) {
		*ptr++='0';
	}
	*ptr='\0';

	// hang on to that string
	char	*data=NULL;
	if (stmt->inputbindstrings.getValue(parameternumber,&data)) {
		stmt->inputbindstrings.remove(parameternumber);
	}
	stmt->inputbindstrings.setValue(parameternumber,string);

	// return the string
	return string;
}

static const char *SQLR_BuildInterval(STMT *stmt,
				int32_t parameternumber,
				SQL_INTERVAL_STRUCT *is) {
	debugFunction();

	// create a string to store the built-up interval
	char	*string=new char[1];

	// FIXME: implement
	string[0]='\0';

	//typedef struct tagSQL_INTERVAL_STRUCT
	//   {
	//   SQLINTERVAL interval_type;
	//   SQLSMALLINT   interval_sign;
	//   union
	//      {
	//      SQL_YEAR_MONTH_STRUCT year_month;
	//      SQL_DAY_SECOND_STRUCT day_second;
	//      } intval;
	//   }SQLINTERVAL_STRUCT;
	//
	//typedef enum
	//   {
	//   SQL_IS_YEAR=1,
	//   SQL_IS_MONTH=2,
	//   SQL_IS_DAY=3,
	//   SQL_IS_HOUR=4,
	//   SQL_IS_MINUTE=5,
	//   SQL_IS_SECOND=6,
	//   SQL_IS_YEAR_TO_MONTH=7,
	//   SQL_IS_DAY_TO_HOUR=8,
	//   SQL_IS_DAY_TO_MINUTE=9,
	//   SQL_IS_DAY_TO_SECOND=10,
	//   SQL_IS_HOUR_TO_MINUTE=11,
	//   SQL_IS_HOUR_TO_SECOND=12,
	//   SQL_IS_MINUTE_TO_SECOND=13,
	//   }SQLINTERVAL;
	//
	//typedef struct tagSQL_YEAR_MONTH
	//   {
	//   SQLUINTEGER year;
	//   SQLUINTEGER month;
	//   }SQL_YEAR_MOHTH_STRUCT;
	//
	//typedef struct tagSQL_DAY_SECOND
	//   {
	//   SQLUINTEGER day;
	//   SQLUNINTEGER hour;
	//   SQLUINTEGER minute;
	//   SQLUINTEGER second;
	//   SQLUINTEGER fraction;
	//   }SQL_DAY_SECOND_STRUCT;

	// hang on to that string
	char	*data=NULL;
	if (stmt->inputbindstrings.getValue(parameternumber,&data)) {
		stmt->inputbindstrings.remove(parameternumber);
	}
	stmt->inputbindstrings.setValue(parameternumber,string);

	// return the string
	return string;
}

static char SQLR_HexToChar(const char input) {
	debugFunction();
	char	ch=input;
	if (ch>=0 && ch<=9) {
		ch=ch+'0';
	} else if (ch>=10 && ch<16) {
		ch=ch-10+'A';
	} else {
		ch='0';
	}
	return ch;
}

static const char *SQLR_BuildGuid(STMT *stmt,
				int32_t parameternumber, SQLGUID *guid) {
	debugFunction();

	// create a string to store the built-up guid
	char	*string=new char[37];

	// decode the guid struct
	uint32_t	data1=guid->Data1;
	for (int16_t index=7; index>=0; index--) {
		string[index]=SQLR_HexToChar(data1%16);
		data1=data1/16;
	}
	string[8]='-';

	uint16_t	data2=guid->Data2;
	for (int16_t index=12; index>=9; index--) {
		string[index]=SQLR_HexToChar(data2%16);
		data2=data2/16;
	}
	string[13]='-';

	uint16_t	data3=guid->Data3;
	for (int16_t index=17; index>=14; index--) {
		string[index]=SQLR_HexToChar(data3%16);
		data3=data3/16;
	}
	string[18]='-';

	string[23]='-';
	for (uint16_t byte=0; byte<8; byte++) {
		uint16_t	index=(byte<2)?(19+byte*2):(24+(byte-2)*2);
		byte_t		data=guid->Data4[byte];
		string[index+1]=SQLR_HexToChar(data%16);
		data=data/16;
		string[index]=SQLR_HexToChar(data%16);
	}
	string[36]='\0';

	// hang on to that string
	char	*data=NULL;
	if (stmt->inputbindstrings.getValue(parameternumber,&data)) {
		stmt->inputbindstrings.remove(parameternumber);
	}
	stmt->inputbindstrings.setValue(parameternumber,string);

	// return the string
	return string;
}

static SQLRETURN SQLR_InputBindParameter(SQLHSTMT statementhandle,
					SQLUSMALLINT parameternumber,
					SQLSMALLINT valuetype,
					SQLSMALLINT parametertype,
					SQLULEN lengthprecision,
					SQLSMALLINT parameterscale,
					SQLPOINTER parametervalue,
					SQLLEN bufferlength,
					SQLLEN *strlen_or_ind) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	SQLRETURN	retval=SQL_SUCCESS;

	// convert parameternumber to a string
	char	*parametername=charstring::parseNumber(parameternumber);
	debugPrintf("  parametername: %s\n",parametername);
	debugPrintf("  lengthprecision: %lld\n",(uint64_t)lengthprecision);
	debugPrintf("  parameterscale: %lld\n",(uint64_t)parameterscale);
	if (stmt->parambindoffsetptr && *(stmt->parambindoffsetptr)) {
		debugPrintf("  stmt->parambindoffsetptr=%lld "
				"(already applied by the caller)\n",
				(uint64_t)*(stmt->parambindoffsetptr));
	}

	bool	dataatexec=false;
	if (strlen_or_ind) {

		debugPrintf("  strlen_or_ind: %lld\n",(int64_t)*strlen_or_ind);

		// handle NULLs by binding a NULL string
		if (*strlen_or_ind==SQL_NULL_DATA) {
			valuetype=SQL_C_CHAR;
			parametervalue=NULL;
		} else

		// catch data-at-exec
		// We're actually faking SQLBindParameter data-at-exec below.
		// See SQLParamData for more details.
		if (*strlen_or_ind==SQL_DATA_AT_EXEC ||
				*strlen_or_ind<=SQL_LEN_DATA_AT_EXEC_OFFSET) {
			dataatexec=true;
		}

	} else {
		debugPrintf("  strlen_or_ind is NULL\n");
	}

	switch (valuetype) {
		case SQL_C_CHAR:
			debugPrintf("  valuetype: SQL_C_CHAR\n");
			// FIXME: support data-at-exec with other types
			if (dataatexec) {
				// FIXME: we need to save the bufferlength too
				debugPrintf("  data at exec\n");
				stmt->dataatexec=true;
				stmt->dataatexecdict.setValue(parameternumber,
								parametervalue);
				// reserve this parameter's slot in the bind
				// list now, in parameter order - necessary for
				// backends that bind by position (eg. sap)
				stmt->cur->inputBind(parametername,"",0);
			} else if (parametertype==SQL_LONGVARCHAR ||
					parametertype==SQL_WLONGVARCHAR) {
				if (!parametervalue ||
					(strlen_or_ind &&
						*strlen_or_ind==0)) {
					debugPrintf("  as CLOB (empty/NULL)\n");
					stmt->cur->inputBindClob(parametername,
						(const char *)parametervalue,
						0);
				} else if (strlen_or_ind &&
						*strlen_or_ind!=SQL_NTS) {
					debugPrintf("  as CLOB: \"%.*s\"\n",
							(int)*strlen_or_ind,
							parametervalue);
					stmt->cur->inputBindClob(parametername,
						(const char *)parametervalue,
						*strlen_or_ind);
				} else {
					debugPrintf("  as CLOB: \"%s\"\n",
							parametervalue);
					stmt->cur->inputBindClob(parametername,
						(const char *)parametervalue,
						charstring::getLength(
						(const char *)parametervalue));
				}
			} else {
				// Don't be tempted to use bufferlength here,
				// it's the size of the buffer, and only
				// used for output binds.  The actual length
				// of the input value is in *strlen_or_indptr,
				// which can be the number of bytes or SQL_NTS.
				// If it's NULL assume SQL_NTS.
				if (strlen_or_ind && *strlen_or_ind!=SQL_NTS) {
					debugPrintf("  value: \"%.*s\"\n",
							(int)*strlen_or_ind,
							parametervalue);
					stmt->cur->inputBind(parametername,
						(const char *)parametervalue,
						*strlen_or_ind);
				} else {
					debugPrintf("  value: \"%s\"\n",
								parametervalue);
					stmt->cur->inputBind(parametername,
						(const char *)parametervalue);
				}
			}
			break;
		case SQL_C_LONG:
			debugPrintf("  valuetype: SQL_C_LONG\n");
			debugPrintf("  value: \"%lld\"\n",
				(int64_t)(*((int32_t *)parametervalue)));
			stmt->cur->inputBind(parametername,
				(int64_t)(*((int32_t *)parametervalue)));
			break;
		case SQL_C_SHORT:
			debugPrintf("  valuetype: SQL_C_SHORT\n");
			debugPrintf("  value: \"%lld\"\n",
				(int64_t)(*((int16_t *)parametervalue)));
			stmt->cur->inputBind(parametername,
				(int64_t)(*((int16_t *)parametervalue)));
			break;
		case SQL_C_FLOAT:
			debugPrintf("  valuetype: SQL_C_FLOAT\n");
			debugPrintf("  value: \"%f\"\n",
				(double)(*((float *)parametervalue)));
			{
			char	floatbuf[32];
			charstring::printf(floatbuf,sizeof(floatbuf),
				"%.9g",
				(double)(*((float *)parametervalue)));
			stmt->cur->inputBind(parametername,floatbuf);
			}
			break;
		case SQL_C_DOUBLE:
			debugPrintf("  valuetype: SQL_C_DOUBLE\n");
			debugPrintf("  value: \"%f\"\n",
				*((double *)parametervalue));
			{
			char	doublebuf[32];
			charstring::printf(doublebuf,sizeof(doublebuf),
				"%.17g",
				*((double *)parametervalue));
			stmt->cur->inputBind(parametername,doublebuf);
			}
			break;
		case SQL_C_NUMERIC:
			debugPrintf("  valuetype: SQL_C_NUMERIC\n");
			debugPrintf("  value: \"%s\"\n",
				SQLR_BuildNumeric(stmt,parameternumber,
					(SQL_NUMERIC_STRUCT *)parametervalue));
			stmt->cur->inputBind(parametername,
				SQLR_BuildNumeric(stmt,parameternumber,
					(SQL_NUMERIC_STRUCT *)parametervalue));
			break;
		case SQL_C_DATE:
		case SQL_C_TYPE_DATE:
			{
			debugPrintf("  valuetype: "
					"SQL_C_DATE/SQL_C_TYPE_DATE\n");
			DATE_STRUCT	*ds=(DATE_STRUCT *)parametervalue;
			debugPrintf("  value: \"%d-%d-%d\"\n",
						ds->year,ds->month,ds->day);
			stmt->cur->inputBind(parametername,
						ds->year,ds->month,ds->day,
						0,0,0,0,NULL,false);
			}
			break;
		case SQL_C_TIME:
		case SQL_C_TYPE_TIME:
			{
			debugPrintf("  valuetype: "
					"SQL_C_TIME/SQL_C_TYPE_TIME\n");
			TIME_STRUCT	*ts=(TIME_STRUCT *)parametervalue;
			debugPrintf("  value: \"%d:%d:%d\"\n",
						ts->hour,ts->minute,ts->second);
			stmt->cur->inputBind(parametername,
						0,0,0,
						ts->hour,ts->minute,ts->second,
						0,NULL,false);
			break;
			}
		case SQL_C_TIMESTAMP:
		case SQL_C_TYPE_TIMESTAMP:
			{
			debugPrintf("  valuetype: "
				"SQL_C_TIMESTAMP/SQL_C_TYPE_TIMESTAMP\n");
			TIMESTAMP_STRUCT	*tss=
					(TIMESTAMP_STRUCT *)parametervalue;
			debugPrintf("  value: \"%d-%d-%d %d:%d:%d:%d\"\n",
					tss->year,tss->month,tss->day,
					tss->hour,tss->minute,tss->second,
					tss->fraction/1000);
			stmt->cur->inputBind(parametername,
					tss->year,tss->month,tss->day,
					tss->hour,tss->minute,tss->second,
					tss->fraction/1000,NULL,false);
			break;
			}
		case SQL_C_INTERVAL_YEAR:
		case SQL_C_INTERVAL_MONTH:
		case SQL_C_INTERVAL_DAY:
		case SQL_C_INTERVAL_HOUR:
		case SQL_C_INTERVAL_MINUTE:
		case SQL_C_INTERVAL_SECOND:
		case SQL_C_INTERVAL_YEAR_TO_MONTH:
		case SQL_C_INTERVAL_DAY_TO_HOUR:
		case SQL_C_INTERVAL_DAY_TO_MINUTE:
		case SQL_C_INTERVAL_DAY_TO_SECOND:
		case SQL_C_INTERVAL_HOUR_TO_MINUTE:
		case SQL_C_INTERVAL_HOUR_TO_SECOND:
		case SQL_C_INTERVAL_MINUTE_TO_SECOND:
			debugPrintf("  valuetype: SQL_C_INTERVAL_XXX\n");
			stmt->cur->inputBind(parametername,
				SQLR_BuildInterval(stmt,parameternumber,
					(SQL_INTERVAL_STRUCT *)parametervalue));
			break;
		//case SQL_C_VARBOOKMARK:
		//	(dup of SQL_C_BINARY)
		case SQL_C_BINARY:
			debugPrintf("  valuetype: "
				"SQL_C_BINARY/SQL_C_VARBOOKMARK\n");
			if (dataatexec) {
				// real value will be supplied later via
				// SQLPutData; stash the application token
				// here so SQLParamData can return it
				debugPrintf("  data at exec\n");
				stmt->dataatexec=true;
				stmt->dataatexecdict.setValue(parameternumber,
								parametervalue);
			} else {
				stmt->cur->inputBindBlob(parametername,
						(const char *)parametervalue,
						(strlen_or_ind)?
							*strlen_or_ind:0);
			}
			break;
		case SQL_C_BIT:
			debugPrintf("  valuetype: SQL_C_BIT\n");
			debugPrintf("  value: \"%s\"\n",parametervalue);
			stmt->cur->inputBind(parametername,
				(charstring::contains("YyTt",
					(const char *)parametervalue) ||
				charstring::convertToInteger(
					(const char *)parametervalue))?"1":"0");
			break;
		case SQL_C_SBIGINT:
			debugPrintf("  valuetype: SQL_C_BIGINT\n");
			debugPrintf("  value: \"%lld\"\n",
				(int64_t)(*((int64_t *)parametervalue)));
			stmt->cur->inputBind(parametername,
				(int64_t)(*((int64_t *)parametervalue)));
			break;
		case SQL_C_UBIGINT:
			debugPrintf("  valuetype: SQL_C_UBIGINT\n");
			debugPrintf("  value: \"%lld\"\n",
				(int64_t)(*((int64_t *)parametervalue)));
			stmt->cur->inputBind(parametername,
				(int64_t)(*((uint64_t *)parametervalue)));
			break;
		case SQL_C_SLONG:
			debugPrintf("  valuetype: SQL_C_SLONG\n");
			debugPrintf("  value: \"%lld\"\n",
				(int64_t)(*((int32_t *)parametervalue)));
			stmt->cur->inputBind(parametername,
				(int64_t)(*((int32_t *)parametervalue)));
			break;
		case SQL_C_SSHORT:
			debugPrintf("  valuetype: SQL_C_SSHORT\n");
			debugPrintf("  value: \"%lld\"\n",
				(int64_t)(*((int16_t *)parametervalue)));
			stmt->cur->inputBind(parametername,
				(int64_t)(*((int16_t *)parametervalue)));
			break;
		case SQL_C_TINYINT:
		case SQL_C_STINYINT:
			debugPrintf("  valuetype: "
				"SQL_C_TINYINT/SQL_C_STINYINT\n");
			debugPrintf("  value: \"%lld\"\n",
					(int64_t)(*((char *)parametervalue)));
			stmt->cur->inputBind(parametername,
					(int64_t)(*((char *)parametervalue)));
			break;
		//case SQL_C_BOOKMARK:
		//	(dup of SQL_C_ULONG)
		case SQL_C_ULONG:
			debugPrintf("  valuetype: "
					"SQL_C_ULONG/SQL_C_BOOKMARK\n");
			debugPrintf("  value: \"%lld\"\n",
				(int64_t)(*((uint32_t *)parametervalue)));
			stmt->cur->inputBind(parametername,
				(int64_t)(*((uint32_t *)parametervalue)));
			break;
		case SQL_C_USHORT:
			debugPrintf("  valuetype: SQL_C_USHORT\n");
			debugPrintf("  value: \"%lld\"\n",
				(int64_t)(*((uint16_t *)parametervalue)));
			stmt->cur->inputBind(parametername,
				(int64_t)(*((uint16_t *)parametervalue)));
			break;
		case SQL_C_UTINYINT:
			debugPrintf("  valuetype: SQL_C_UTINYINT\n");
			debugPrintf("  value: \"%lld\"\n",
				(int64_t)(*((byte_t *)parametervalue)));
			stmt->cur->inputBind(parametername,
				(int64_t)(*((byte_t *)parametervalue)));
			break;
		case SQL_C_GUID:
			{
			debugPrintf("  valuetype: SQL_C_GUID\n");
			stmt->cur->inputBind(parametername,
				SQLR_BuildGuid(stmt,parameternumber,
						(SQLGUID *)parametervalue));
			}
			break;
		default:
			debugPrintf("  invalid valuetype\n");
			retval=SQL_ERROR;
			break;
	}

	delete[] parametername;

	return retval;
}

static SQLRETURN SQLR_OutputBindParameter(SQLHSTMT statementhandle,
					SQLUSMALLINT parameternumber,
					SQLSMALLINT valuetype,
					SQLSMALLINT parametertype,
					SQLULEN lengthprecision,
					SQLSMALLINT parameterscale,
					SQLPOINTER parametervalue,
					SQLLEN bufferlength,
					SQLLEN *strlen_or_ind);

static SQLRETURN SQLR_InputOutputBindParameter(
					SQLHSTMT statementhandle,
					SQLUSMALLINT parameternumber,
					SQLSMALLINT valuetype,
					SQLSMALLINT parametertype,
					SQLULEN lengthprecision,
					SQLSMALLINT parameterscale,
					SQLPOINTER parametervalue,
					SQLLEN bufferlength,
					SQLLEN *strlen_or_ind) {
	debugFunction();

	// FIXME:
	// Currently, SQL Relay doesn't support lob input/output binds.
	// Handle them as output binds for now.
	switch (valuetype) {
		//case SQL_C_VARBOOKMARK:
		//	(dup of SQL_C_BINARY)
		case SQL_C_BINARY:
			return SQLR_OutputBindParameter(
					statementhandle,
					parameternumber,
					valuetype,
					parametertype,
					lengthprecision,
					parameterscale,
					parametervalue,
					bufferlength,
					strlen_or_ind);
	}

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	SQLRETURN	retval=SQL_SUCCESS;

	// convert parameternumber to a string
	char	*parametername=charstring::parseNumber(parameternumber);

	debugPrintf("  parametername: %s\n",parametername);
	debugPrintf("  parameternumber: %d\n",parameternumber);
	debugPrintf("  valuetype: %d\n",valuetype);
	debugPrintf("  lengthprecision: %lld\n",(uint64_t)lengthprecision);
	debugPrintf("  parameterscale: %d\n",parameterscale);
	debugPrintf("  bufferlength: %lld\n",(uint64_t)bufferlength);
	debugPrintf("  strlen_or_ind: %lld\n",(uint64_t)strlen_or_ind);

	switch (valuetype) {
		case SQL_C_CHAR:
		case SQL_C_BIT:
			debugPrintf("  valuetype: SQL_C_CHAR/SQL_C_BIT\n");
			debugPrintf("  value: \"%s\"\n",parametervalue);
			stmt->cur->defineInputOutputBindString(parametername,
						(const char *)parametervalue,
								bufferlength);
			break;
		case SQL_C_LONG:
		case SQL_C_SLONG:
		//case SQL_C_BOOKMARK:
		//	(dup of SQL_C_ULONG)
			debugPrintf("  valuetype: SQL_C_(S)LONG\n");
			debugPrintf("  value: \"%lld\"\n",
				(int64_t)(*((int32_t *)parametervalue)));
			stmt->cur->defineInputOutputBindInteger(parametername,
				(int64_t)(*((int32_t *)parametervalue)));
			break;
		case SQL_C_ULONG:
			debugPrintf("  valuetype: SQL_C_ULONG\n");
			debugPrintf("  value: \"%lld\"\n",
				(int64_t)(*((uint32_t *)parametervalue)));
			stmt->cur->defineInputOutputBindInteger(parametername,
				(int64_t)(*((uint32_t *)parametervalue)));
			break;
		case SQL_C_SBIGINT:
			debugPrintf("  valuetype: SQL_C_SBIGINT\n");
			debugPrintf("  value: \"%lld\"\n",
				(int64_t)(*((int64_t *)parametervalue)));
			stmt->cur->defineInputOutputBindInteger(parametername,
				(int64_t)(*((int64_t *)parametervalue)));
			break;
			break;
		case SQL_C_UBIGINT:
			debugPrintf("  valuetype: SQL_C_USBIGINT\n");
			debugPrintf("  value: \"%lld\"\n",
				(int64_t)(*((uint64_t *)parametervalue)));
			stmt->cur->defineInputOutputBindInteger(parametername,
				(int64_t)(*((uint64_t *)parametervalue)));
			break;
		case SQL_C_SHORT:
		case SQL_C_SSHORT:
			debugPrintf("  valuetype: SQL_C_(S)SHORT\n");
			debugPrintf("  value: \"%lld\"\n",
				(int64_t)(*((int16_t *)parametervalue)));
			stmt->cur->defineInputOutputBindInteger(parametername,
				(int64_t)(*((int16_t *)parametervalue)));
			break;
		case SQL_C_USHORT:
			debugPrintf("  valuetype: SQL_C_USHORT\n");
			debugPrintf("  value: \"%lld\"\n",
				(int64_t)(*((uint16_t *)parametervalue)));
			stmt->cur->defineInputOutputBindInteger(parametername,
				(int64_t)(*((uint16_t *)parametervalue)));
			break;
		case SQL_C_TINYINT:
		case SQL_C_STINYINT:
			debugPrintf("  valuetype: SQL_C_(S)TINYINT\n");
			debugPrintf("  value: \"%lld\"\n",
				(int64_t)(*((char *)parametervalue)));
			stmt->cur->defineInputOutputBindInteger(parametername,
				(int64_t)(*((char *)parametervalue)));
			break;
		case SQL_C_UTINYINT:
			debugPrintf("  valuetype: SQL_C_UTINYINT\n");
			debugPrintf("  value: \"%lld\"\n",
				(int64_t)(*((byte_t *)parametervalue)));
			stmt->cur->defineInputOutputBindInteger(parametername,
				(int64_t)(*((byte_t *)parametervalue)));
			break;
		case SQL_C_FLOAT:
			debugPrintf("  valuetype: SQL_C_FLOAT\n");
			debugPrintf("  value: \"%f\"\n",
				(double)(*((float *)parametervalue)));
			stmt->cur->defineInputOutputBindDouble(parametername,
				(float)(*((float *)parametervalue)),
				lengthprecision,
				parameterscale);
			break;
		case SQL_C_DOUBLE:
			debugPrintf("  valuetype: SQL_C_DOUBLE\n");
			debugPrintf("  value: \"%f\"\n",
				*((double *)parametervalue));
			stmt->cur->defineInputOutputBindDouble(parametername,
				*((double *)parametervalue),
				lengthprecision,
				parameterscale);
			break;
		case SQL_C_NUMERIC:
			{
			debugPrintf("  valuetype: SQL_C_NUMERIC\n");
			const char	*numeric=SQLR_BuildNumeric(
					stmt,parameternumber,
					(SQL_NUMERIC_STRUCT *)parametervalue);
			debugPrintf("  value: \"%s\"\n",numeric);
			// bind as a string, the result will be parsed
			stmt->cur->defineInputOutputBindString(parametername,
								numeric,128);
			}
			break;
		case SQL_C_DATE:
		case SQL_C_TYPE_DATE:
			{
			debugPrintf("  valuetype: SQL_C_DATE/SQL_C_TYPE_DATE\n");
			DATE_STRUCT	*ds=(DATE_STRUCT *)parametervalue;
			debugPrintf("  value: \"%d-%d-%d\"\n",
						ds->year,ds->month,ds->day);
			stmt->cur->defineInputOutputBindDate(parametername,
						ds->year,ds->month,ds->day,
						0,0,0,0,NULL,false);
			}
			break;
		case SQL_C_TIME:
		case SQL_C_TYPE_TIME:
			{
			debugPrintf("  valuetype: SQL_C_TIME/SQL_C_TYPE_TIME\n");
			TIME_STRUCT	*ts=(TIME_STRUCT *)parametervalue;
			debugPrintf("  value: \"%d:%d:%d\"\n",
						ts->hour,ts->minute,ts->second);
			stmt->cur->defineInputOutputBindDate(parametername,
						0,0,0,
						ts->hour,ts->minute,ts->second,
						0,NULL,false);
			break;
			}
		case SQL_C_TIMESTAMP:
		case SQL_C_TYPE_TIMESTAMP:
			{
			debugPrintf("  valuetype: "
				"SQL_C_TIMESTAMP/SQL_C_TYPE_TIMESTAMP\n");
			TIMESTAMP_STRUCT	*tss=
					(TIMESTAMP_STRUCT *)parametervalue;
			debugPrintf("  value: \"%d-%d-%d %d:%d:%d:%d\"\n",
					tss->year,tss->month,tss->day,
					tss->hour,tss->minute,tss->second,
					tss->fraction/1000);
			stmt->cur->defineInputOutputBindDate(parametername,
					tss->year,tss->month,tss->day,
					tss->hour,tss->minute,tss->second,
					tss->fraction/1000,NULL,false);
			break;
			}
			break;
		case SQL_C_INTERVAL_YEAR:
		case SQL_C_INTERVAL_MONTH:
		case SQL_C_INTERVAL_DAY:
		case SQL_C_INTERVAL_HOUR:
		case SQL_C_INTERVAL_MINUTE:
		case SQL_C_INTERVAL_SECOND:
		case SQL_C_INTERVAL_YEAR_TO_MONTH:
		case SQL_C_INTERVAL_DAY_TO_HOUR:
		case SQL_C_INTERVAL_DAY_TO_MINUTE:
		case SQL_C_INTERVAL_DAY_TO_SECOND:
		case SQL_C_INTERVAL_HOUR_TO_MINUTE:
		case SQL_C_INTERVAL_HOUR_TO_SECOND:
		case SQL_C_INTERVAL_MINUTE_TO_SECOND:
			debugPrintf("  valuetype: SQL_C_INTERVAL_XXX\n");
			// bind as a string, the result will be parsed
			stmt->cur->defineInputOutputBindString(parametername,
						(const char *)parametervalue,
								128);
			break;
		//case SQL_C_VARBOOKMARK:
		//	(dup of SQL_C_BINARY)
		case SQL_C_BINARY:
			debugPrintf("  valuetype: "
				"SQL_C_BINARY/SQL_C_VARBOOKMARK\n");
			//stmt->cur->defineInputOutputBindBlob(parametername);
			break;
		case SQL_C_GUID:
			debugPrintf("  valuetype: SQL_C_GUID\n");
			// bind as a string, the result will be parsed
			stmt->cur->defineInputOutputBindString(parametername,
						(const char *)parametervalue,
								128);
			break;
		default:
			debugPrintf("  invalid valuetype\n");
			retval=SQL_ERROR;
			break;
	}

	delete[] parametername;

	return retval;
}

static SQLRETURN SQLR_OutputBindParameter(SQLHSTMT statementhandle,
					SQLUSMALLINT parameternumber,
					SQLSMALLINT valuetype,
					SQLSMALLINT parametertype,
					SQLULEN lengthprecision,
					SQLSMALLINT parameterscale,
					SQLPOINTER parametervalue,
					SQLLEN bufferlength,
					SQLLEN *strlen_or_ind) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	SQLRETURN	retval=SQL_SUCCESS;

	// convert parameternumber to a string
	char	*parametername=charstring::parseNumber(parameternumber);

	debugPrintf("  parametername: %s\n",parametername);
	debugPrintf("  parameternumber: %d\n",parameternumber);
	debugPrintf("  valuetype: %d\n",valuetype);
	debugPrintf("  lengthprecision: %lld\n",(uint64_t)lengthprecision);
	debugPrintf("  parameterscale: %d\n",parameterscale);
	debugPrintf("  bufferlength: %lld\n",(uint64_t)bufferlength);
	debugPrintf("  strlen_or_ind: %lld\n",(uint64_t)strlen_or_ind);

	switch (valuetype) {
		case SQL_C_CHAR:
		case SQL_C_BIT:
			debugPrintf("  valuetype: SQL_C_CHAR/SQL_C_BIT\n");
			if (parametertype==SQL_LONGVARCHAR ||
					parametertype==SQL_WLONGVARCHAR) {
				// CLOB output bind; the server fills the
				// buffer from a real LOB rather than a
				// fixed-size padded string
				stmt->cur->defineOutputBindClob(parametername);
			} else {
				stmt->cur->defineOutputBindString(
						parametername,bufferlength);
			}
			break;
		case SQL_C_LONG:
		case SQL_C_SBIGINT:
		case SQL_C_UBIGINT:
		case SQL_C_SHORT:
		case SQL_C_TINYINT:
		case SQL_C_SLONG:
		case SQL_C_SSHORT:
		case SQL_C_STINYINT:
		//case SQL_C_BOOKMARK:
		//	(dup of SQL_C_ULONG)
		case SQL_C_ULONG:
		case SQL_C_USHORT:
		case SQL_C_UTINYINT:
			debugPrintf("  valuetype: SQL_C_(INT of some kind)\n");
			stmt->cur->defineOutputBindInteger(parametername);
			break;
		case SQL_C_FLOAT:
		case SQL_C_DOUBLE:
			debugPrintf("  valuetype: SQL_C_FLOAT/SQL_C_DOUBLE\n");
			stmt->cur->defineOutputBindDouble(parametername);
			break;
		case SQL_C_NUMERIC:
			debugPrintf("  valuetype: SQL_C_NUMERIC\n");
			// bind as a string, the result will be parsed
			stmt->cur->defineOutputBindString(parametername,128);
			break;
		case SQL_C_DATE:
		case SQL_C_TYPE_DATE:
			debugPrintf("  valuetype: SQL_C_DATE/SQL_C_TYPE_DATE\n");
			stmt->cur->defineOutputBindDate(parametername);
			break;
		case SQL_C_TIME:
		case SQL_C_TYPE_TIME:
			debugPrintf("  valuetype: SQL_C_TIME/SQL_C_TYPE_TIME\n");
			stmt->cur->defineOutputBindDate(parametername);
			break;
		case SQL_C_TIMESTAMP:
		case SQL_C_TYPE_TIMESTAMP:
			debugPrintf("  valuetype: "
				"SQL_C_TIMESTAMP/SQL_C_TYPE_TIMESTAMP\n");
			stmt->cur->defineOutputBindDate(parametername);
			break;
		case SQL_C_INTERVAL_YEAR:
		case SQL_C_INTERVAL_MONTH:
		case SQL_C_INTERVAL_DAY:
		case SQL_C_INTERVAL_HOUR:
		case SQL_C_INTERVAL_MINUTE:
		case SQL_C_INTERVAL_SECOND:
		case SQL_C_INTERVAL_YEAR_TO_MONTH:
		case SQL_C_INTERVAL_DAY_TO_HOUR:
		case SQL_C_INTERVAL_DAY_TO_MINUTE:
		case SQL_C_INTERVAL_DAY_TO_SECOND:
		case SQL_C_INTERVAL_HOUR_TO_MINUTE:
		case SQL_C_INTERVAL_HOUR_TO_SECOND:
		case SQL_C_INTERVAL_MINUTE_TO_SECOND:
			debugPrintf("  valuetype: SQL_C_INTERVAL_XXX\n");
			// bind as a string, the result will be parsed
			stmt->cur->defineOutputBindString(parametername,128);
			break;
		//case SQL_C_VARBOOKMARK:
		//	(dup of SQL_C_BINARY)
		case SQL_C_BINARY:
			debugPrintf("  valuetype: "
				"SQL_C_BINARY/SQL_C_VARBOOKMARK\n");
			stmt->cur->defineOutputBindBlob(parametername);
			break;
		case SQL_C_GUID:
			debugPrintf("  valuetype: SQL_C_GUID\n");
			// bind as a string, the result will be parsed
			stmt->cur->defineOutputBindString(parametername,128);
			break;
		default:
			debugPrintf("  invalid valuetype\n");
			retval=SQL_ERROR;
			break;
	}

	delete[] parametername;

	return retval;
}

// stashes an output or input/output bind in "binds" so each execute can
// rebind it and copy its value out to the application buffer
static void SQLR_StashOutputBind(STMT *stmt,
					dictionary<int32_t,outputbind *> *binds,
					SQLUSMALLINT parameternumber,
					SQLSMALLINT valuetype,
					SQLSMALLINT parametertype,
					SQLULEN lengthprecision,
					SQLSMALLINT parameterscale,
					SQLPOINTER parametervalue,
					SQLLEN bufferlength,
					SQLLEN *strlen_or_ind) {
	outputbind	*ob;
	if (!binds->getValue(parameternumber,&ob)) {
		ob=new outputbind;
		binds->setValue(parameternumber,ob);
	}
	ob->parameternumber=parameternumber;
	ob->valuetype=valuetype;
	ob->parametertype=parametertype;
	ob->lengthprecision=lengthprecision;
	ob->parameterscale=parameterscale;
	ob->parametervalue=parametervalue;
	ob->bufferlength=bufferlength;
	ob->strlen_or_ind=strlen_or_ind;
}

static SQLRETURN SQLR_SQLBindParameter(SQLHSTMT statementhandle,
					SQLUSMALLINT parameternumber,
					SQLSMALLINT inputoutputtype,
					SQLSMALLINT valuetype,
					SQLSMALLINT parametertype,
					SQLULEN lengthprecision,
					SQLSMALLINT parameterscale,
					SQLPOINTER parametervalue,
					SQLLEN bufferlength,
					SQLLEN *strlen_or_ind) {
	debugFunction();

	STMT	*stmt=(STMT *)statementhandle;
	if (statementhandle==SQL_NULL_HSTMT || !stmt || !stmt->cur) {
		debugPrintf("  NULL stmt handle\n");
		return SQL_INVALID_HANDLE;
	}

	debugPrintf("  parametertype: %d\n",parametertype);

	switch (inputoutputtype) {
		case SQL_PARAM_INPUT:
			debugPrintf("  inputoutputtype: "
						"SQL_PARAM_INPUT\n");
			{
			// stash the descriptor so each SQLExecute can
			// re-read the application buffer
			inputbind	*ib;
			if (!stmt->inputbinds.getValue(parameternumber,&ib)) {
				ib=new inputbind;
				stmt->inputbinds.setValue(parameternumber,ib);
			}
			ib->parameternumber=parameternumber;
			ib->valuetype=valuetype;
			ib->parametertype=parametertype;
			ib->lengthprecision=lengthprecision;
			ib->parameterscale=parameterscale;
			ib->parametervalue=parametervalue;
			ib->bufferlength=bufferlength;
			ib->strlen_or_ind=strlen_or_ind;
			}
			return SQLR_InputBindParameter(statementhandle,
							parameternumber,
							valuetype,
							parametertype,
							lengthprecision,
							parameterscale,
							parametervalue,
							bufferlength,
							strlen_or_ind);
		case SQL_PARAM_INPUT_OUTPUT:
			debugPrintf("  inputoutputtype: "
						"SQL_PARAM_INPUT_OUTPUT\n");
			// binary input/output binds are handled as output binds
			SQLR_StashOutputBind(stmt,
					(valuetype==SQL_C_BINARY)?
						&stmt->outputbinds:
						&stmt->inputoutputbinds,
					parameternumber,valuetype,
					parametertype,lengthprecision,
					parameterscale,parametervalue,
					bufferlength,strlen_or_ind);
			return SQLR_InputOutputBindParameter(statementhandle,
							parameternumber,
							valuetype,
							parametertype,
							lengthprecision,
							parameterscale,
							parametervalue,
							bufferlength,
							strlen_or_ind);
		case SQL_PARAM_OUTPUT:
			debugPrintf("  inputoutputtype: "
						"SQL_PARAM_OUTPUT\n");
			SQLR_StashOutputBind(stmt,&stmt->outputbinds,
					parameternumber,valuetype,
					parametertype,lengthprecision,
					parameterscale,parametervalue,
					bufferlength,strlen_or_ind);
			return SQLR_OutputBindParameter(statementhandle,
							parameternumber,
							valuetype,
							parametertype,
							lengthprecision,
							parameterscale,
							parametervalue,
							bufferlength,
							strlen_or_ind);
		default:
			debugPrintf("  invalid inputoutputtype\n");
			return SQL_ERROR;
	}
}

SQLRETURN SQL_API SQLBindParameter(SQLHSTMT statementhandle,
					SQLUSMALLINT parameternumber,
					SQLSMALLINT inputoutputtype,
					SQLSMALLINT valuetype,
					SQLSMALLINT parametertype,
					SQLULEN lengthprecision,
					SQLSMALLINT parameterscale,
					SQLPOINTER parametervalue,
					SQLLEN bufferlength,
					SQLLEN *strlen_or_ind) {
	debugFunction();
	return SQLR_SQLBindParameter(statementhandle,
					parameternumber,
					inputoutputtype,
					valuetype,
					parametertype,
					lengthprecision,
					parameterscale,
					parametervalue,
					bufferlength,
					strlen_or_ind);
}

#ifdef _WIN32

#define SQLR_BOX	101
#define SQLR_LABEL	102
#define SQLR_EDIT	103
#define SQLR_OK		104
#define SQLR_CANCEL	105

static HINSTANCE	hinst;
static HWND		mainwindow;
static HWND		dsnedit;
static HWND		serveredit;
static HWND		portedit;
static HWND		socketedit;
static HWND		useredit;
static HWND		passwordedit;
static HWND		retrytimeedit;
static HWND		triesedit;
static HWND		krbedit;
static HWND		krbserviceedit;
static HWND		krbmechedit;
static HWND		krbflagsedit;
static HWND		tlsedit;
static HWND		tlsversionedit;
static HWND		tlscertificateedit;
static HWND		tlspasswordedit;
static HWND		tlsciphersedit;
static HWND		tlsvalidateedit;
static HWND		tlscaedit;
static HWND		tlsdepthedit;
static HWND		dbedit;
static HWND		debugedit;
static HWND		columnnamecaseedit;
static HWND		resultsetbuffersizeedit;
static HWND		dontgetcolumninfoedit;
static HWND		nullsasnullsedit;
static HWND		lazyconnectedit;
static HWND		autocommitedit;
static HWND		mapdatetimetodateedit;
static HWND		mapdatetotimestampedit;
static HWND		mapnewdatetotimestampedit;
static HWND		bindvariabledelimitersedit;

static const char	sqlrwindowclass[]="SQLRWindowClass";
static const int	labelwidth=135;
static const int	labelheight=18;
static const int	labeloffset=2;
static const int	labelcount=12;
static const int	editwidth=120;
static const int	xoffset=8;
static const int	yoffset=8;
static const int	boxwidth=labelwidth+editwidth+xoffset*3;
static const int	mainwindowwidth=boxwidth*3+xoffset*5;
static const int	boxheight=yoffset+
					labelcount*labelheight+
					labelcount*labeloffset+yoffset;
static const int	buttonheight=24;
static const int	buttonwidth=74;
static const int	mainwindowheight=yoffset+
					boxheight+yoffset+
					buttonheight+yoffset;

static WORD				dsnrequest;
static dictionary< char *, char * >	dsndict;

BOOL DllMain(HANDLE hinstdll, DWORD fdwreason, LPVOID lpvreserved) {
	debugFunction();

	if (fdwreason==DLL_PROCESS_ATTACH) {
		hinst=(HINSTANCE)hinstdll;
	}
	return TRUE;
}

static void createLabel(HWND parent, const char *label,
			int x, int y, int width, int height) {
	debugFunction();
	debugPrintf("  label: %s\n",label);

	HWND	labelwin=CreateWindow("STATIC",label,
					WS_CHILD|WS_VISIBLE|SS_RIGHT,
					x,y,width,height,
					parent,(HMENU)SQLR_LABEL,hinst,NULL);
	SendMessage(labelwin,
			WM_SETFONT,
			(WPARAM)GetStockObject(DEFAULT_GUI_FONT),
			MAKELPARAM(FALSE,0));

	debugPrintf("  success\n");
}

static HWND createEdit(HWND parent, const char *defaultvalue,
			int x, int y, int width, int height,
			int charlimit, bool numeric, bool first) {
	debugFunction();
	debugPrintf("  default value: %s\n",defaultvalue);

	DWORD	style=WS_CHILD|WS_VISIBLE|WS_BORDER|WS_TABSTOP|ES_LEFT;
	if (numeric) {
		style|=ES_NUMBER;
	}
	if (first) {
		style|=WS_GROUP;
	}
	HWND	editwin=CreateWindow("EDIT",(defaultvalue)?defaultvalue:"",
					style,x,y,width,height,
					parent,(HMENU)SQLR_EDIT,hinst,NULL);
	SendMessage(editwin,
			WM_SETFONT,
			(WPARAM)GetStockObject(DEFAULT_GUI_FONT),
			MAKELPARAM(FALSE,0));
	SendMessage(editwin,
			EM_SETLIMITTEXT,
			MAKEWPARAM(charlimit,0),
			MAKELPARAM(FALSE,0));

	debugPrintf("  success\n");
	return editwin;
}

static void createButton(HWND parent, const char *label,
					int x, int y, HMENU id,
					bool first) {
	debugFunction();
	debugPrintf("  label: %s\n",label);

	DWORD	style=WS_CHILD|WS_VISIBLE|WS_TABSTOP;
	if (first) {
		style|=WS_GROUP;
	}
	HWND	buttonwin=CreateWindow("BUTTON",label,style,
					x,y,buttonwidth,buttonheight,
					parent,id,hinst,NULL);
	SendMessage(buttonwin,
			WM_SETFONT,
			(WPARAM)GetStockObject(DEFAULT_GUI_FONT),
			MAKELPARAM(FALSE,0));

	debugPrintf("  success\n");
}

static void createControls(HWND hwnd) {
	debugFunction();

	// create boxes to surround the labels and edits
	debugPrintf("  box1\n");
	HWND	box1=CreateWindowEx(WS_EX_CONTROLPARENT,
				"STATIC","",
				WS_CHILD|WS_VISIBLE|SS_GRAYFRAME,
				xoffset,
				yoffset,
				boxwidth,
				boxheight,
				hwnd,(HMENU)SQLR_BOX,hinst,NULL);

	debugPrintf("  box2\n");
	HWND	box2=CreateWindowEx(WS_EX_CONTROLPARENT,
				"STATIC","",
				WS_CHILD|WS_VISIBLE|SS_GRAYFRAME,
				xoffset+boxwidth+xoffset,
				yoffset,
				boxwidth,
				boxheight,
				hwnd,(HMENU)SQLR_BOX,hinst,NULL);

	debugPrintf("  box3\n");
	HWND	box3=CreateWindowEx(WS_EX_CONTROLPARENT,
				"STATIC","",
				WS_CHILD|WS_VISIBLE|SS_GRAYFRAME,
				xoffset+boxwidth+xoffset+boxwidth+xoffset,
				yoffset,
				boxwidth,
				boxheight,
				hwnd,(HMENU)SQLR_BOX,hinst,NULL);

	debugPrintf("  labels...\n");

	// create labels...
	int	x=xoffset;
	int	y=yoffset;
	createLabel(box1,"DSN Name",
			x,y,labelwidth,labelheight);
	createLabel(box1,"Server",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box1,"Port",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box1,"Socket",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box1,"User",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box1,"Password",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box1,"Retry Time",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box1,"Tries",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box1,"Database",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box1,"Debug",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	y=yoffset;
	createLabel(box2,"Enable Kerberos",
			x,y,
			labelwidth,labelheight);
	createLabel(box2,"Kerberos Service",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box2,"Kerberos Mech",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box2,"Kerberos Flags",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box2,"Enable TLS",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box2,"TLS Version",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box2,"TLS Certificate",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box2,"TLS Certificate Password",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box2,"TLS Ciphers",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box2,"TLS Validation",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box2,"TLS Certificate Authority",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box2,"TLS Depth",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	y=yoffset;
	createLabel(box3,"Column Name Case",
			x,y,
			labelwidth,labelheight);
	createLabel(box3,"Result Set Buffer Size",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box3,"Don't Get Column Info",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box3,"Nulls As Nulls",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box3,"Lazy Connect",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box3,"Auto Commit",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box3,"Map DateTime To Date",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box3,"Map Date To TimeStamp",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box3,"Map NewDate To TimeStamp",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);
	createLabel(box3,"Bind Variable Delimiters",
			x,y+=(labelheight+labeloffset),
			labelwidth,labelheight);

	debugPrintf("  edits...\n");

	// create edits...
	x=xoffset+labelwidth+xoffset;
	y=yoffset;
	dsnedit=createEdit(box1,
			dsndict.getValue("DSN"),
			x,y,editwidth,labelheight,
			1024,false,true);
	serveredit=createEdit(box1,
			dsndict.getValue("Server"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1024,false,false);
	portedit=createEdit(box1,
			dsndict.getValue("Port"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			6,true,false);
	socketedit=createEdit(box1,
			dsndict.getValue("Socket"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1024,false,false);
	useredit=createEdit(box1,
			dsndict.getValue("User"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1024,false,false);
	passwordedit=createEdit(box1,
			dsndict.getValue("Password"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1024,false,false);
	retrytimeedit=createEdit(box1,
			dsndict.getValue("RetryTime"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			11,true,false);
	triesedit=createEdit(box1,
			dsndict.getValue("Tries"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			6,true,false);
	dbedit=createEdit(box1,
			dsndict.getValue("Db"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1024,false,false);
	debugedit=createEdit(box1,
			dsndict.getValue("Debug"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1024,false,false);
	y=yoffset;
	krbedit=createEdit(box2,
			dsndict.getValue("Krb"),
			x,y,editwidth,labelheight,
			3,false,false);
	krbserviceedit=createEdit(box2,
			dsndict.getValue("Krbservice"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1024,false,false);
	krbmechedit=createEdit(box2,
			dsndict.getValue("Krbmech"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1024,false,false);
	krbflagsedit=createEdit(box2,
			dsndict.getValue("Krbflags"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1024,false,false);
	tlsedit=createEdit(box2,
			dsndict.getValue("Tls"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			3,false,false);
	tlsversionedit=createEdit(box2,
			dsndict.getValue("Tlsversion"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1024,false,false);
	tlscertificateedit=createEdit(box2,
			dsndict.getValue("Tlscert"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1024,false,false);
	tlspasswordedit=createEdit(box2,
			dsndict.getValue("Tlspassword"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1024,false,false);
	tlsciphersedit=createEdit(box2,
			dsndict.getValue("Tlsciphers"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1024,false,false);
	tlsvalidateedit=createEdit(box2,
			dsndict.getValue("Tlsvalidate"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			9,false,false);
	tlscaedit=createEdit(box2,
			dsndict.getValue("Tlsca"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1024,false,false);
	tlsdepthedit=createEdit(box2,
			dsndict.getValue("Tlsdepth"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			20,false,false);
	y=yoffset;
	columnnamecaseedit=createEdit(box3,
			dsndict.getValue("ColumnNameCase"),
			x,y,editwidth,labelheight,
			5,false,false);
	resultsetbuffersizeedit=createEdit(box3,
			dsndict.getValue("ResultSetBufferSize"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			20,true,false);
	dontgetcolumninfoedit=createEdit(box3,
			dsndict.getValue("DontGetColumnInfo"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1,true,false);
	nullsasnullsedit=createEdit(box3,
			dsndict.getValue("NullsAsNulls"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1,true,false);
	lazyconnectedit=createEdit(box3,
			dsndict.getValue("LazyConnect"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1,true,false);
	autocommitedit=createEdit(box3,
			dsndict.getValue("AutoCommit"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			8,false,false);
	mapdatetimetodateedit=createEdit(box3,
			dsndict.getValue("MapDateTimeToDate"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1,true,false);
	mapdatetotimestampedit=createEdit(box3,
			dsndict.getValue("MapDateToTimeStamp"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1,true,false);
	mapnewdatetotimestampedit=createEdit(box3,
			dsndict.getValue("MapNewDateToTimeStamp"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			1,true,false);
	bindvariabledelimitersedit=createEdit(box3,
			dsndict.getValue("BindVariableDelimiters"),
			x,y+=(labelheight+labeloffset),editwidth,labelheight,
			4,false,false);

	debugPrintf("  buttons...\n");

	// create buttons...
	x=mainwindowwidth-xoffset-buttonwidth-xoffset-buttonwidth;
	y=yoffset+boxheight+yoffset;
	createButton(hwnd,"OK",x,y,(HMENU)SQLR_OK,true);
	createButton(hwnd,"Cancel",x+=buttonwidth+xoffset,y,
					(HMENU)SQLR_CANCEL,false);

	debugPrintf("  focus...\n");

	// set focus
	SetFocus(dsnedit);

	debugPrintf("  success\n");
}

static void parseDsn(const char *dsn) {
	debugFunction();

	// if the dsn is empty then set some defaults and return...
	if (charstring::isNullOrEmpty(dsn)) {

		debugPrintf("  empty dsn, returning defaults\n");

		// provide some defaults...
		dsndict.setValue("Port",charstring::duplicate("9000"));
		dsndict.setValue("RetryTime",charstring::duplicate("0"));
		dsndict.setValue("Tries",charstring::duplicate("1"));
		dsndict.setValue("Krb",charstring::duplicate("no"));
		dsndict.setValue("Krbservice",charstring::duplicate(""));
		dsndict.setValue("Krbmech",charstring::duplicate(""));
		dsndict.setValue("Krbflags",charstring::duplicate(""));
		dsndict.setValue("Tls",charstring::duplicate("no"));
		dsndict.setValue("Tlsversion",charstring::duplicate(""));
		dsndict.setValue("Tlscert",charstring::duplicate(""));
		dsndict.setValue("Tlspassword",charstring::duplicate(""));
		dsndict.setValue("Tlsciphers",charstring::duplicate(""));
		dsndict.setValue("Tlsvalidate",charstring::duplicate(""));
		dsndict.setValue("Tlsca",charstring::duplicate(""));
		dsndict.setValue("Tlsdepth",charstring::duplicate(""));
		dsndict.setValue("Db",charstring::duplicate(""));
		dsndict.setValue("Debug",charstring::duplicate("0"));
		dsndict.setValue("ColumnNameCase",
					charstring::duplicate("mixed"));
		dsndict.setValue("ResultSetBufferSize",
					charstring::duplicate("0"));
		dsndict.setValue("DontGetColumnInfo",
					charstring::duplicate("0"));
		dsndict.setValue("NullsAsNulls",
					charstring::duplicate("0"));
		dsndict.setValue("LazyConnect",
					charstring::duplicate("1"));
		dsndict.setValue("AutoCommit",
					charstring::duplicate(""));
		dsndict.setValue("MapDateTimeToDate",
					charstring::duplicate("0"));
		dsndict.setValue("MapDateToTimeStamp",
					charstring::duplicate("0"));
		dsndict.setValue("MapNewDateToTimeStamp",
					charstring::duplicate("0"));
		dsndict.setValue("BindVariableDelimiters",
					charstring::duplicate("?:@$"));

		debugPrintf("  success...\n");
		return;
	}

	debugPrintf("  non-empty dsn, parsing\n");

	// dsn is formatted like:
	// DSN=xxx\0Server=xxx\0Port=xxx\0\0
	for (const char *c=dsn; c && *c; c=c+charstring::getLength(c)+1) {
		char		**parts;
		uint64_t	partcount;
		charstring::split(c,"=",true,&parts,&partcount);
		dsndict.setValue(parts[0],parts[1]);
	}

	debugPrintf("  parsed successfully\n");

	// But, it usually just contains the DSN name itself and
	// the rest of the bits of data have to be fetched...

	// get the name of the dsn that we were given
	const char	*dsnval=dsndict.getValue("DSN");

	debugPrintf("  DSN=%s\n",dsnval);
	debugPrintf("  getting other values...\n");

	// get the rest of the data...
	if (!dsndict.getValue("Server")) {
		char	*server=new char[1024];
		SQLGetPrivateProfileString(dsnval,"Server","",
						server,1024,ODBC_INI);
		dsndict.setValue("Server",server);
	}
	if (!dsndict.getValue("Port")) {
		char	*port=new char[6];
		SQLGetPrivateProfileString(dsnval,"Port","9000",
						port,6,ODBC_INI);
		dsndict.setValue("Port",port);
	}
	if (!dsndict.getValue("Socket")) {
		char	*socket=new char[1024];
		SQLGetPrivateProfileString(dsnval,"Socket","",
						socket,1024,ODBC_INI);
		dsndict.setValue("Socket",socket);
	}
	if (!dsndict.getValue("User")) {
		char	*user=new char[1024];
		SQLGetPrivateProfileString(dsnval,"User","",
						user,1024,ODBC_INI);
		dsndict.setValue("User",user);
	}
	if (!dsndict.getValue("Password")) {
		// SQLGetPrivateProfileString doesn't appear to be able to
		// extract Passwords on all platforms.
		parameterstring	pstr;
		pstr.parse(dsnval);
		dsndict.setValue("Password",
			charstring::duplicate(pstr.getValue("Password")));
	}
	if (!dsndict.getValue("RetryTime")) {
		char	*retrytime=new char[11];
		SQLGetPrivateProfileString(dsnval,"RetryTime","0",
						retrytime,11,ODBC_INI);
		dsndict.setValue("RetryTime",retrytime);
	}
	if (!dsndict.getValue("Tries")) {
		char	*tries=new char[6];
		SQLGetPrivateProfileString(dsnval,"Tries","1",
						tries,6,ODBC_INI);
		dsndict.setValue("Tries",tries);
	}
	if (!dsndict.getValue("Krb")) {
		char	*krb=new char[4];
		SQLGetPrivateProfileString(dsnval,"Krb","no",
						krb,4,ODBC_INI);
		dsndict.setValue("Krb",krb);
	}
	if (!dsndict.getValue("Krbservice")) {
		char	*krbservice=new char[1024];
		SQLGetPrivateProfileString(dsnval,"Krbservice","",
						krbservice,1024,ODBC_INI);
		dsndict.setValue("Krbservice",krbservice);
	}
	if (!dsndict.getValue("Krbmech")) {
		char	*krbmech=new char[1024];
		SQLGetPrivateProfileString(dsnval,"Krbmech","",
						krbmech,1024,ODBC_INI);
		dsndict.setValue("Krbmech",krbmech);
	}
	if (!dsndict.getValue("Krbflags")) {
		char	*krbflags=new char[1024];
		SQLGetPrivateProfileString(dsnval,"Krbflags","",
						krbflags,1024,ODBC_INI);
		dsndict.setValue("Krbflags",krbflags);
	}
	if (!dsndict.getValue("Tls")) {
		char	*tls=new char[4];
		SQLGetPrivateProfileString(dsnval,"Tls","no",
						tls,4,ODBC_INI);
		dsndict.setValue("Tls",tls);
	}
	if (!dsndict.getValue("Tlsversion")) {
		char	*tlsversion=new char[16];
		SQLGetPrivateProfileString(dsnval,"Tlsversion","",
						tlsversion,16,ODBC_INI);
		dsndict.setValue("Tlsversion",tlsversion);
	}
	if (!dsndict.getValue("Tlscert")) {
		char	*tlscert=new char[1024];
		SQLGetPrivateProfileString(dsnval,"Tlscert","",
						tlscert,1024,ODBC_INI);
		dsndict.setValue("Tlscert",tlscert);
	}
	if (!dsndict.getValue("Tlspassword")) {
		char	*tlspassword=new char[1024];
		SQLGetPrivateProfileString(dsnval,"Tlspassword","",
						tlspassword,1024,ODBC_INI);
		dsndict.setValue("Tlspassword",tlspassword);
	}
	if (!dsndict.getValue("Tlsciphers")) {
		char	*tlsciphers=new char[1024];
		SQLGetPrivateProfileString(dsnval,"Tlsciphers","",
						tlsciphers,1024,ODBC_INI);
		dsndict.setValue("Tlsciphers",tlsciphers);
	}
	if (!dsndict.getValue("Tlsvalidate")) {
		char	*tlsvalidate=new char[1024];
		SQLGetPrivateProfileString(dsnval,"Tlsvalidate","",
						tlsvalidate,1024,ODBC_INI);
		dsndict.setValue("Tlsvalidate",tlsvalidate);
	}
	if (!dsndict.getValue("Tlsca")) {
		char	*tlsca=new char[1024];
		SQLGetPrivateProfileString(dsnval,"Tlsca","",
						tlsca,1024,ODBC_INI);
		dsndict.setValue("Tlsca",tlsca);
	}
	if (!dsndict.getValue("Tlsdepth")) {
		char	*tlsdepth=new char[6];
		SQLGetPrivateProfileString(dsnval,"Tlsdepth","",
						tlsdepth,6,ODBC_INI);
		dsndict.setValue("Tlsdepth",tlsdepth);
	}
	if (!dsndict.getValue("Db")) {
		char	*db=new char[1024];
		SQLGetPrivateProfileString(dsnval,"Db","",
						db,1024,ODBC_INI);
		dsndict.setValue("Db",db);
	}
	if (!dsndict.getValue("Debug")) {
		char	*debug=new char[1024];
		SQLGetPrivateProfileString(dsnval,"Debug","",
						debug,1024,ODBC_INI);
		dsndict.setValue("Debug",debug);
	}
	if (!dsndict.getValue("ColumnNameCase")) {
		char	*columnnamecase=new char[6];
		SQLGetPrivateProfileString(dsnval,"ColumnNameCase","mixed",
						columnnamecase,6,ODBC_INI);
		dsndict.setValue("ColumnNameCase",columnnamecase);
	}
	if (!dsndict.getValue("ResultSetBufferSize")) {
		char	*resultsetbuffersize=new char[20];
		SQLGetPrivateProfileString(dsnval,"ResultSetBufferSize","0",
					resultsetbuffersize,20,ODBC_INI);
		dsndict.setValue("ResultSetBufferSize",resultsetbuffersize);
	}
	if (!dsndict.getValue("DontGetColumnInfo")) {
		char	*dontgetcolumninfo=new char[2];
		SQLGetPrivateProfileString(dsnval,"DontGetColumnInfo","0",
						dontgetcolumninfo,2,ODBC_INI);
		dsndict.setValue("DontGetColumnInfo",dontgetcolumninfo);
	}
	if (!dsndict.getValue("NullsAsNulls")) {
		char	*nullsasnulls=new char[2];
		SQLGetPrivateProfileString(dsnval,"NullsAsNulls","0",
						nullsasnulls,2,ODBC_INI);
		dsndict.setValue("NullsAsNulls",nullsasnulls);
	}
	if (!dsndict.getValue("LazyConnect")) {
		char	*lazyconnect=new char[2];
		SQLGetPrivateProfileString(dsnval,"LazyConnect","1",
						lazyconnect,2,ODBC_INI);
		dsndict.setValue("LazyConnect",lazyconnect);
	}
	if (!dsndict.getValue("AutoCommit")) {
		char	*autocommit=new char[9];
		SQLGetPrivateProfileString(dsnval,"AutoCommit","",
						autocommit,9,ODBC_INI);
		dsndict.setValue("AutoCommit",autocommit);
	}
	if (!dsndict.getValue("MapDateTimeToDate")) {
		char	*mapdatetimetodate=new char[2];
		SQLGetPrivateProfileString(dsnval,"MapDateTimeToDate","0",
					mapdatetimetodate,2,ODBC_INI);
		dsndict.setValue("MapDateTimeToDate",mapdatetimetodate);
	}
	if (!dsndict.getValue("MapDateToTimeStamp")) {
		char	*mapdatetotimestamp=new char[2];
		SQLGetPrivateProfileString(dsnval,"MapDateToTimeStamp","0",
					mapdatetotimestamp,2,ODBC_INI);
		dsndict.setValue("MapDateToTimeStamp",mapdatetotimestamp);
	}
	if (!dsndict.getValue("MapNewDateToTimeStamp")) {
		char	*mapnewdatetotimestamp=new char[2];
		SQLGetPrivateProfileString(dsnval,"MapNewDateToTimeStamp","0",
					mapnewdatetotimestamp,2,ODBC_INI);
		dsndict.setValue("MapNewDateToTimeStamp",mapnewdatetotimestamp);
	}
	if (!dsndict.getValue("BindVariableDelimiters")) {
		char	*bindvariabledelimiters=new char[5];
		SQLGetPrivateProfileString(dsnval,"BindVariableDelimiters",
					"?:@$",
					bindvariabledelimiters,5,ODBC_INI);
		dsndict.setValue("BindVariableDelimiters",
					bindvariabledelimiters);
	}

	debugPrintf("  success...\n");
}

static void dsnError() {
	debugFunction();

	DWORD	pferrorcode;
	char	errormsg[SQL_MAX_MESSAGE_LENGTH+1];
	
	for (WORD ierror=1; ierror<=16; ierror++) {
		if (SQLInstallerError(ierror,&pferrorcode,
					errormsg,sizeof(errormsg),
					NULL)==SQL_NO_DATA) {
			return;
		}

		MessageBox(NULL,errormsg,"Error",MB_OK|MB_ICONERROR);
	}
}

static bool validDsn() {
	debugFunction();

	// FIXME: SQLValidDSN always seems to return false
	return true;

	if (SQLValidDSN(dsndict.getValue("DSN"))==FALSE) {
		dsnError();
		return false;
	}
	return true;
}

static bool removeDsn() {
	debugFunction();
	
	if (SQLRemoveDSNFromIni(dsndict.getValue("DSN"))==FALSE) {
		dsnError();
		return false;
	}
	return true;
}

static void getDsnFromUi() {
	debugFunction();

	// populate dsndict from values in edit windows...

	// DSN...
	int	len=GetWindowTextLength(dsnedit);
	char	*data=new char[len+1];
	GetWindowText(dsnedit,data,len+1);
	delete[] dsndict.getValue("DSN");
	dsndict.setValue("DSN",data);

	// Server...
	len=GetWindowTextLength(serveredit);
	data=new char[len+1];
	GetWindowText(serveredit,data,len+1);
	delete[] dsndict.getValue("Server");
	dsndict.setValue("Server",data);

	// Port...
	len=GetWindowTextLength(portedit);
	data=new char[len+1];
	GetWindowText(portedit,data,len+1);
	delete[] dsndict.getValue("Port");
	dsndict.setValue("Port",data);

	// Socket...
	len=GetWindowTextLength(socketedit);
	data=new char[len+1];
	GetWindowText(socketedit,data,len+1);
	delete[] dsndict.getValue("Socket");
	dsndict.setValue("Socket",data);

	// User...
	len=GetWindowTextLength(useredit);
	data=new char[len+1];
	GetWindowText(useredit,data,len+1);
	delete[] dsndict.getValue("User");
	dsndict.setValue("User",data);

	// Password...
	len=GetWindowTextLength(passwordedit);
	data=new char[len+1];
	GetWindowText(passwordedit,data,len+1);
	delete[] dsndict.getValue("Password");
	dsndict.setValue("Password",data);

	// Retry Time...
	len=GetWindowTextLength(retrytimeedit);
	data=new char[len+1];
	GetWindowText(retrytimeedit,data,len+1);
	delete[] dsndict.getValue("RetryTime");
	dsndict.setValue("RetryTime",data);

	// Tries...
	len=GetWindowTextLength(triesedit);
	data=new char[len+1];
	GetWindowText(triesedit,data,len+1);
	delete[] dsndict.getValue("Tries");
	dsndict.setValue("Tries",data);

	// Krb
	len=GetWindowTextLength(krbedit);
	data=new char[len+1];
	GetWindowText(krbedit,data,len+1);
	delete[] dsndict.getValue("Krb");
	dsndict.setValue("Krb",data);

	// Krbservice
	len=GetWindowTextLength(krbserviceedit);
	data=new char[len+1];
	GetWindowText(krbserviceedit,data,len+1);
	delete[] dsndict.getValue("Krbservice");
	dsndict.setValue("Krbservice",data);

	// Krbmech
	len=GetWindowTextLength(krbmechedit);
	data=new char[len+1];
	GetWindowText(krbmechedit,data,len+1);
	delete[] dsndict.getValue("Krbmech");
	dsndict.setValue("Krbmech",data);

	// Krbflags
	len=GetWindowTextLength(krbflagsedit);
	data=new char[len+1];
	GetWindowText(krbflagsedit,data,len+1);
	delete[] dsndict.getValue("Krbflags");
	dsndict.setValue("Krbflags",data);

	// Tls
	len=GetWindowTextLength(tlsedit);
	data=new char[len+1];
	GetWindowText(tlsedit,data,len+1);
	delete[] dsndict.getValue("Tls");
	dsndict.setValue("Tls",data);

	// Tlsversion
	len=GetWindowTextLength(tlsversionedit);
	data=new char[len+1];
	GetWindowText(tlsversionedit,data,len+1);
	delete[] dsndict.getValue("Tlsversion");
	dsndict.setValue("Tlsversion",data);

	// Tlscert
	len=GetWindowTextLength(tlscertificateedit);
	data=new char[len+1];
	GetWindowText(tlscertificateedit,data,len+1);
	delete[] dsndict.getValue("Tlscert");
	dsndict.setValue("Tlscert",data);

	// Tlspassword
	len=GetWindowTextLength(tlspasswordedit);
	data=new char[len+1];
	GetWindowText(tlspasswordedit,data,len+1);
	delete[] dsndict.getValue("Tlspassword");
	dsndict.setValue("Tlspassword",data);

	// Tlsciphers
	len=GetWindowTextLength(tlsciphersedit);
	data=new char[len+1];
	GetWindowText(tlsciphersedit,data,len+1);
	delete[] dsndict.getValue("Tlsciphers");
	dsndict.setValue("Tlsciphers",data);

	// Tlsvalidate
	len=GetWindowTextLength(tlsvalidateedit);
	data=new char[len+1];
	GetWindowText(tlsvalidateedit,data,len+1);
	delete[] dsndict.getValue("Tlsvalidate");
	dsndict.setValue("Tlsvalidate",data);

	// Tlsca
	len=GetWindowTextLength(tlscaedit);
	data=new char[len+1];
	GetWindowText(tlscaedit,data,len+1);
	delete[] dsndict.getValue("Tlsca");
	dsndict.setValue("Tlsca",data);

	// Tlsdepth
	len=GetWindowTextLength(tlsdepthedit);
	data=new char[len+1];
	GetWindowText(tlsdepthedit,data,len+1);
	delete[] dsndict.getValue("Tlsdepth");
	dsndict.setValue("Tlsdepth",data);

	// Db
	len=GetWindowTextLength(dbedit);
	data=new char[len+1];
	GetWindowText(dbedit,data,len+1);
	delete[] dsndict.getValue("Db");
	dsndict.setValue("Db",data);

	// Debug...
	len=GetWindowTextLength(debugedit);
	data=new char[len+1];
	GetWindowText(debugedit,data,len+1);
	delete[] dsndict.getValue("Debug");
	dsndict.setValue("Debug",data);

	// ColumnNameCase
	len=GetWindowTextLength(columnnamecaseedit);
	data=new char[len+1];
	GetWindowText(columnnamecaseedit,data,len+1);
	delete[] dsndict.getValue("ColumnNameCase");
	dsndict.setValue("ColumnNameCase",data);

	// ResultSetBufferSize
	len=GetWindowTextLength(resultsetbuffersizeedit);
	data=new char[len+1];
	GetWindowText(resultsetbuffersizeedit,data,len+1);
	delete[] dsndict.getValue("ResultSetBufferSize");
	dsndict.setValue("ResultSetBufferSize",data);

	// DontGetColumnInfo
	len=GetWindowTextLength(dontgetcolumninfoedit);
	data=new char[len+1];
	GetWindowText(dontgetcolumninfoedit,data,len+1);
	delete[] dsndict.getValue("DontGetColumnInfo");
	dsndict.setValue("DontGetColumnInfo",data);

	// NullsAsNulls
	len=GetWindowTextLength(nullsasnullsedit);
	data=new char[len+1];
	GetWindowText(nullsasnullsedit,data,len+1);
	delete[] dsndict.getValue("NullsAsNulls");
	dsndict.setValue("NullsAsNulls",data);

	// LazyConnect
	len=GetWindowTextLength(lazyconnectedit);
	data=new char[len+1];
	GetWindowText(lazyconnectedit,data,len+1);
	delete[] dsndict.getValue("LazyConnect");
	dsndict.setValue("LazyConnect",data);

	// AutoCommit
	len=GetWindowTextLength(autocommitedit);
	data=new char[len+1];
	GetWindowText(autocommitedit,data,len+1);
	delete[] dsndict.getValue("AutoCommit");
	dsndict.setValue("AutoCommit",data);

	// MapDateTimeToDate
	len=GetWindowTextLength(mapdatetimetodateedit);
	data=new char[len+1];
	GetWindowText(mapdatetimetodateedit,data,len+1);
	delete[] dsndict.getValue("MapDateTimeToDate");
	dsndict.setValue("MapDateTimeToDate",data);

	// MapDateToTimeStamp
	len=GetWindowTextLength(mapdatetotimestampedit);
	data=new char[len+1];
	GetWindowText(mapdatetotimestampedit,data,len+1);
	delete[] dsndict.getValue("MapDateToTimeStamp");
	dsndict.setValue("MapDateToTimeStamp",data);

	// MapNewDateToTimeStamp
	len=GetWindowTextLength(mapnewdatetotimestampedit);
	data=new char[len+1];
	GetWindowText(mapnewdatetotimestampedit,data,len+1);
	delete[] dsndict.getValue("MapNewDateToTimeStamp");
	dsndict.setValue("MapNewDateToTimeStamp",data);

	// BindVariableDelimiters
	len=GetWindowTextLength(bindvariabledelimitersedit);
	data=new char[len+1];
	GetWindowText(bindvariabledelimitersedit,data,len+1);
	delete[] dsndict.getValue("BindVariableDelimiters");
	dsndict.setValue("BindVariableDelimiters",data);
}

static bool writeDsn() {
	debugFunction();

	const char	*dsnname=dsndict.getValue("DSN");
	if (SQLWriteDSNToIni(dsnname,SQL_RELAY)==FALSE) {
		dsnError();
		return false;
	}
	for (listnode< char * > *key=dsndict.getKeys()->getFirst();
						key; key=key->getNext()) {
		if (!charstring::compare(key->getValue(),"DSN")) {
			continue;
		}
		if (SQLWritePrivateProfileString(
					dsnname,
					key->getValue(),
					dsndict.getValue(key->getValue()),
					ODBC_INI)==FALSE) {
			return false;
		}
	}
	return true;
}


static bool saveDsn() {
	debugFunction();

	// validate dsn
	if (!validDsn()) {
		return false;
	}

	// add/config...
	bool	success=false;
	switch (dsnrequest) {
		case ODBC_ADD_DSN:
			getDsnFromUi();
			success=writeDsn();
			break;
		case ODBC_CONFIG_DSN:
			if (removeDsn()) {
				getDsnFromUi();
				success=writeDsn();
			}
			break;
	}

	return success;
}

static LRESULT CALLBACK windowProc(HWND hwnd, UINT umsg,
				WPARAM wparam, LPARAM lparam) {
	debugFunction();

	switch (umsg) {
		case WM_CREATE:
			debugPrintf("  WM_CREATE\n");
			createControls(hwnd);
			break;
		case WM_CLOSE:
			debugPrintf("  WM_CLOSE\n");
			DestroyWindow(hwnd);
			break;
		case WM_DESTROY:
			debugPrintf("  WM_DESTROY\n");
			PostQuitMessage(0);
			break;
		case WM_COMMAND:
			debugPrintf("  WM_COMMAND\n");
			switch (GetDlgCtrlID((HWND)lparam)) {
				case SQLR_OK:
					debugPrintf("  SQLR_OK\n");
					if (saveDsn()) {
						DestroyWindow(mainwindow);
					}
					break;
				case SQLR_CANCEL:
					debugPrintf("  SQLR_CANCEL\n");
					DestroyWindow(mainwindow);
					break;
			}
		default:
			debugPrintf("  default\n");
			return DefWindowProc(hwnd,umsg,wparam,lparam);
	}
	return 0;
}

BOOL INSTAPI ConfigDSN(HWND hwndparent, WORD frequest,
			LPCSTR lpszdriver, LPCSTR lpszattributes) {
	debugFunction();

	// sanity check
	if (!hwndparent) {
		// FIXME: actually, if this is null, just use the
		// data provided in lpszattributes non-interactively
		return FALSE;
	}

	// parse the dsn
	parseDsn(lpszattributes);

	// handle remove directly...
	if (frequest==ODBC_REMOVE_DSN) {
		bool	success=(validDsn() && removeDsn());
		return (success)?TRUE:FALSE;
	}

	// save request type
	dsnrequest=frequest;

	// display a dialog box displaying values supplied in lpszattributes
	// and prompting the user for data not supplied

	debugPrintf("  ConfigDSN create window class...\n");

	// create a window class...
	WNDCLASS	wcx;
	wcx.style=0;
	wcx.lpfnWndProc=windowProc;
	wcx.cbClsExtra=0;
	wcx.cbWndExtra=0;
	wcx.hInstance=hinst;
	wcx.hIcon=LoadIcon(NULL,IDI_APPLICATION);
	wcx.hCursor=LoadCursor(NULL,IDC_ARROW);
	wcx.hbrBackground=(HBRUSH)COLOR_WINDOW;
	wcx.lpszMenuName=NULL;
	wcx.lpszClassName=sqlrwindowclass;
	if (RegisterClass(&wcx)==FALSE) {
		return FALSE;
	}

	debugPrintf("  ConfigDSN adjust window rect...\n");

	// figure out how big the outside of the window needs to be,
	// based on the desired size of the inside...
	RECT	rect;
	rect.left=0;
	rect.top=0;
	rect.right=mainwindowwidth;
	rect.bottom=mainwindowheight;
	AdjustWindowRect(&rect,
			WS_CAPTION|WS_SYSMENU|WS_THICKFRAME,
			false);

	stringbuffer	reqtitle;
	if (frequest==ODBC_ADD_DSN) {
		reqtitle.append("Create a New Data Source to ");
		reqtitle.append(SQL_RELAY);
	} else {
		reqtitle.append(SQL_RELAY);
		reqtitle.append(" Data Source Configuration");
	}

	debugPrintf("  ConfigDSN create dialog...\n");

	// create the dialog window...
	mainwindow=CreateWindowEx(WS_EX_CONTROLPARENT,
				sqlrwindowclass,
				reqtitle.getString(),
				WS_OVERLAPPED|WS_CAPTION|
				WS_SYSMENU|WS_THICKFRAME,
				CW_USEDEFAULT,
				CW_USEDEFAULT,
				rect.right-rect.left,
				rect.bottom-rect.top,
				NULL,
				NULL,
				hinst,
				NULL);
	if (!mainwindow) {
		return FALSE;
	}

	debugPrintf("  ConfigDSN show window...\n");

	// show the window and take input...
	ShowWindow(mainwindow,SW_SHOWDEFAULT);
	UpdateWindow(mainwindow);
	MSG	msg;
	while (GetMessage(&msg,NULL,0,0)>0) {
		if (IsDialogMessage(mainwindow,&msg)==FALSE) {
			TranslateMessage(&msg);
			DispatchMessage(&msg);
		}
	}

	debugPrintf("  ConfigDSN clean up...\n");

	// clean up
	UnregisterClass(sqlrwindowclass,hinst);

	// FIXME: clean up dsndict

	debugPrintf("  ConfigDSN success\n");

	return TRUE;
}

#endif

}

/*
 * End to end D-Bus test: a private dbus-daemon, a child process with an echo service and the
 * test as client. It checks marshalling of every EdbusData type both ways, method replies,
 * error replies and signals, so the D-Bus backend can be changed with confidence.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <unistd.h>
#include <sys/wait.h>
#include <string>

#include <edelib/EdbusConnection.h>
#include <edelib/EdbusMessage.h>
#include <edelib/EdbusList.h>
#include <edelib/EdbusDict.h>

#include "UnitTest.h"

EDELIB_NS_USE

#define SERVICE  "org.equinoxproject.EdelibTest"
#define PATH     "/org/equinoxproject/EdelibTest"
#define IFACE    "org.equinoxproject.EdelibTest"

static pid_t daemon_pid = -1;

/* starts a private session bus and points DBUS_SESSION_BUS_ADDRESS at it */
static bool start_bus(void) {
	if(access("/usr/bin/dbus-daemon", X_OK) != 0) return false;

	int fds[2];
	if(pipe(fds) != 0) return false;

	daemon_pid = fork();
	if(daemon_pid == 0) {
		close(fds[0]);
		char fd[16];
		snprintf(fd, sizeof(fd), "%d", fds[1]);
		execl("/usr/bin/dbus-daemon", "dbus-daemon", "--session", "--nofork", "--nopidfile",
		      "--print-address", fd, (char*)NULL);
		_exit(127);
	}

	close(fds[1]);
	char addr[512] = {0};
	ssize_t n = read(fds[0], addr, sizeof(addr) - 1);
	close(fds[0]);
	if(n <= 0) return false;

	addr[strcspn(addr, "\n")] = '\0';
	setenv("DBUS_SESSION_BUS_ADDRESS", addr, 1);
	return true;
}

static void stop_bus(void) {
	if(daemon_pid > 0) {
		kill(daemon_pid, SIGTERM);
		waitpid(daemon_pid, NULL, 0);
		daemon_pid = -1;
	}
}

static int echo_method(const EdbusMessage *m, void *d) {
	EdbusConnection *c = (EdbusConnection*)d;
	EdbusMessage reply;

	if(strcmp(m->member(), "Echo") == 0) {
		reply.create_reply(*m);
		for(EdbusMessage::const_iterator it = m->begin(); it != m->end(); ++it)
			reply.append(*it);
	} else if(strcmp(m->member(), "Fail") == 0) {
		reply.create_error_reply(*m, "expected failure");
	} else if(strcmp(m->member(), "Signal") == 0) {
		/* answer with a signal carrying the sender's arguments, then an empty reply */
		EdbusMessage sig;
		sig.create_signal(PATH, IFACE, "Echoed");
		for(EdbusMessage::const_iterator it = m->begin(); it != m->end(); ++it)
			sig.append(*it);
		c->send(sig);
		reply.create_reply(*m);
	} else if(strcmp(m->member(), "Quit") == 0) {
		reply.create_reply(*m);
		c->send(reply);
		exit(0);
	} else {
		return 0;
	}

	c->send(reply);
	return 1;
}

static pid_t start_service(void) {
	int fds[2];
	if(pipe(fds) != 0) return -1;

	pid_t pid = fork();
	if(pid == 0) {
		close(fds[0]);
		EdbusConnection c;
		bool ok = c.connect(EDBUS_SESSION) && c.request_name(SERVICE);
		c.register_object(PATH);
		c.method_callback(echo_method, &c);
		c.setup_listener();

		char st = ok ? '1' : '0';
		if(write(fds[1], &st, 1) != 1) _exit(1);
		close(fds[1]);

		while(c.wait(1000))
			;
		_exit(0);
	}

	close(fds[1]);
	char st = 0;
	if(read(fds[0], &st, 1) != 1) st = 0;
	close(fds[0]);
	return st == '1' ? pid : -1;
}

static EdbusData sample_data(void) {
	/* struct with every basic type, typed empty array, arrays, dicts with variants, nesting */
	EdbusList s = EdbusList::create_struct();
	s.append(EdbusData::from_byte(200));
	s.append(EdbusData::from_bool(true));
	s.append(EdbusData::from_int16(-1234));
	s.append(EdbusData::from_uint16(54321));
	s.append(EdbusData::from_int32(-123456789));
	s.append(EdbusData::from_uint32(3000000000u));
	s.append(EdbusData::from_int64(-1234567890123LL));
	s.append(EdbusData::from_uint64(12345678901234ULL));
	s.append(EdbusData::from_double(3.25));
	// UTF-8 bytes of an n-tilde, a u-acute and a quoted word, as escapes to keep the source ASCII
	s.append(EdbusData::from_string("\xc3\xb1" "and\xc3\xba \"quoted\""));
	s.append(EdbusData::from_object_path(EdbusObjectPath("/a/b/c")));

	EdbusList strs = EdbusList::create_array();
	strs.append(EdbusData::from_string("one"));
	strs.append(EdbusData::from_string("two"));
	s.append(EdbusData::from_array(strs));

	EdbusDict dict;
	EdbusVariant v1; v1.value = EdbusData::from_int32(7);
	EdbusVariant v2; v2.value = EdbusData::from_array(strs);
	dict.append(EdbusData::from_string("seven"), EdbusData::from_variant(v1));
	dict.append(EdbusData::from_string("list"), EdbusData::from_variant(v2));
	s.append(EdbusData::from_dict(dict));

	EdbusList inner = EdbusList::create_struct();
	inner.append(EdbusData::from_int32(1));
	inner.append(EdbusData::from_string("inner"));
	EdbusList structs = EdbusList::create_array();
	structs.append(EdbusData::from_struct(inner));
	structs.append(EdbusData::from_struct(inner));
	s.append(EdbusData::from_array(structs));

	return EdbusData::from_struct(s);
}

UT_FUNC(EdbusRoundTrip, "Test D-Bus messages end to end")
{
	if(!start_bus()) {
		/* not a failure of edelib: the test needs a D-Bus daemon to talk to */
		printf("EdbusRoundTrip: skipped, /usr/bin/dbus-daemon is not available\n");
		return;
	}

	pid_t svc = start_service();
	UT_VERIFY( svc > 0 );
	if(svc <= 0) { stop_bus(); return; }

	EdbusConnection c;
	UT_VERIFY( c.connect(EDBUS_SESSION) );
	UT_VERIFY( c.unique_name() != NULL && c.unique_name()[0] == ':' );

	/* every type there and back */
	EdbusMessage call, reply;
	call.create_method_call(SERVICE, PATH, IFACE, "Echo");
	EdbusData data = sample_data();
	call.append(data);
	call.append(EdbusData::from_array(EdbusList::create_array(EDBUS_TYPE_STRING)));
	call.append(EdbusData::from_string("last"));

	UT_VERIFY( c.send_with_reply_and_block(call, 5000, reply) );
	UT_VERIFY( reply.size() == 3 );
	EdbusMessage::const_iterator it = reply.begin();
	if(reply.size() == 3) {
		UT_VERIFY( *it == data );
		++it;
		UT_VERIFY( it->is_array() && it->to_array().size() == 0 );
		++it;
		UT_VERIFY( it->is_string() && strcmp(it->to_string(), "last") == 0 );
	}
	UT_VERIFY( reply.signature() != NULL && strcmp(reply.signature() + strlen(reply.signature()) - 3, "ass") == 0 );

	/* error replies */
	EdbusMessage fail, fail_reply;
	fail.create_method_call(SERVICE, PATH, IFACE, "Fail");
	UT_VERIFY( !c.send_with_reply_and_block(fail, 5000, fail_reply) );
	UT_VERIFY( c.error() != NULL && c.error()->message() && strcmp(c.error()->message(), "expected failure") == 0 );

	/* signals: listen, ask the service to emit one, wait for it */
	static int got_signal = 0;
	static std::string got_text;
	EdbusConnection listener;
	UT_VERIFY( listener.connect(EDBUS_SESSION) );
	listener.add_signal_match(PATH, IFACE, "Echoed");
	listener.signal_callback([](const EdbusMessage *m, void *) -> int {
		if(m->member() && strcmp(m->member(), "Echoed") == 0 && m->size() == 1) {
			got_signal++;
			got_text = m->begin()->to_string();
		}
		return 1;
	}, NULL);
	listener.setup_listener();

	EdbusMessage ask, ask_reply;
	ask.create_method_call(SERVICE, PATH, IFACE, "Signal");
	ask.append(EdbusData::from_string("hello"));
	UT_VERIFY( c.send_with_reply_and_block(ask, 5000, ask_reply) );

	for(int i = 0; i < 20 && !got_signal; i++)
		listener.wait(100);
	UT_VERIFY( got_signal == 1 );
	UT_VERIFY( got_text == "hello" );

	/* a method call to a name nobody owns fails */
	EdbusMessage nobody, nobody_reply;
	nobody.create_method_call("org.equinoxproject.Nobody", PATH, IFACE, "Echo");
	UT_VERIFY( !c.send_with_reply_and_block(nobody, 2000, nobody_reply) );

	EdbusMessage quit, quit_reply;
	quit.create_method_call(SERVICE, PATH, IFACE, "Quit");
	c.send_with_reply_and_block(quit, 2000, quit_reply);
	waitpid(svc, NULL, 0);

	c.disconnect();
	listener.disconnect();
	stop_bus();
}

#include <edelib/LabwcSession.h>
#include <edelib/Missing.h>
#include <stdlib.h>
#include <unistd.h>
#include <fstream>
#include <sstream>
#include <string>
#include "UnitTest.h"

EDELIB_NS_USE

static std::string read_all(const std::string &path) {
	std::ifstream in(path);
	std::stringstream ss;
	ss << in.rdbuf();
	return ss.str();
}

UT_FUNC(LabwcEnvironmentTest, "Test labwc environment file helpers")
{
	const char *old = getenv("XDG_CONFIG_HOME");
	std::string saved = old ? old : "";

	char tmpl[] = "/tmp/edelib-labwc-XXXXXX";
	char *dir = mkdtemp(tmpl);
	UT_VERIFY(dir != NULL);
	edelib_setenv("XDG_CONFIG_HOME", dir, 1);

	std::string v;
	UT_VERIFY( labwc_environment_get("XKB_DEFAULT_LAYOUT", v) == false );

	/* creates labwc/ and the file */
	UT_VERIFY( labwc_environment_set("XKB_DEFAULT_LAYOUT", "es") );
	UT_VERIFY( labwc_environment_get("XKB_DEFAULT_LAYOUT", v) );
	UT_VERIFY( v == "es" );

	/* other lines and comments are kept, the variable is replaced in place */
	{
		std::ofstream out(labwc_environment_path(), std::ios::trunc);
		out << "# keyboard\nXKB_DEFAULT_MODEL=pc105\nXKB_DEFAULT_LAYOUT = us,de\nXKB_DEFAULT_LAYOUT=fr\n";
	}
	UT_VERIFY( labwc_environment_get("XKB_DEFAULT_LAYOUT", v) );
	UT_VERIFY( v == "fr" );
	UT_VERIFY( session_keyboard_layout() == "fr" );

	UT_VERIFY( labwc_environment_set("XKB_DEFAULT_LAYOUT", "es,us") );
	UT_VERIFY( read_all(labwc_environment_path()) == "# keyboard\nXKB_DEFAULT_MODEL=pc105\nXKB_DEFAULT_LAYOUT=es,us\n" );
	UT_VERIFY( session_keyboard_layout() == "es" );

	/* a commented assignment is not a value */
	{
		std::ofstream out(labwc_environment_path(), std::ios::trunc);
		out << "#XKB_DEFAULT_LAYOUT=it\n";
	}
	UT_VERIFY( labwc_environment_get("XKB_DEFAULT_LAYOUT", v) == false );

	unlink(labwc_environment_path().c_str());
	std::string sub = std::string(dir) + "/labwc";
	rmdir(sub.c_str());
	rmdir(dir);

	if(saved.empty())
		edelib_unsetenv("XDG_CONFIG_HOME");
	else
		edelib_setenv("XDG_CONFIG_HOME", saved.c_str(), 1);
}

#include <edelib/CompositorSession.h>

UT_FUNC(CompositorSystemKeyboardTest, "Test reading the keyboard of the system")
{
	char tmpl[] = "/tmp/edelib-kbd-XXXXXX";
	char *dir = mkdtemp(tmpl);
	UT_VERIFY(dir != NULL);
	std::string path = std::string(dir) + "/keyboard";
	{
		std::ofstream out(path);
		out << "# KEYBOARD CONFIGURATION FILE\nXKBMODEL=\"pc105\"\nXKBLAYOUT=\"es\"\nXKBVARIANT=''\nXKBOPTIONS=\"ctrl:nocaps,grp:alt_shift_toggle\"\nBACKSPACE=\"guess\"\n";
	}

	SystemKeyboard k = system_keyboard(path.c_str());
	UT_VERIFY( k.model == "pc105" );
	UT_VERIFY( k.layout == "es" );
	UT_VERIFY( k.variant == "" );
	UT_VERIFY( k.options == "ctrl:nocaps,grp:alt_shift_toggle" );

	/* a file that does not exist, and no variables: nothing known */
	edelib_unsetenv("XKB_DEFAULT_LAYOUT");
	SystemKeyboard n = system_keyboard("/nonexistent/keyboard");
	UT_VERIFY( n.layout == "" );

	/* no session: no socket, and commands fail instead of hanging */
	edelib_setenv("XDG_RUNTIME_DIR", dir, 1);
	edelib_setenv("WAYLAND_DISPLAY", "wayland-test", 1);
	UT_VERIFY( compositor_session() == false );
	UT_VERIFY( compositor_command("ready") == false );
	UT_VERIFY( compositor_command("set a\nb") == false );
	edelib_unsetenv("WAYLAND_DISPLAY");
	UT_VERIFY( compositor_socket_path().empty() );

	unlink(path.c_str());
	rmdir(dir);
}

#include <edelib/Db.h>

UT_FUNC(CompositorBindingTest, "Test saving and removing bindings without a compositor")
{
	char tmpl[] = "/tmp/edelib-bind-XXXXXX";
	char *dir = mkdtemp(tmpl);
	UT_VERIFY(dir != NULL);
	edelib_setenv("XDG_CONFIG_HOME", dir, 1);
	edelib_unsetenv("WAYLAND_DISPLAY");

	UT_VERIFY( compositor_binding_set("Super+L", "exec", "ede-screen-lock") );
	UT_VERIFY( compositor_binding_set("Super+L\nx", "exec", "") == false );
	UT_VERIFY( compositor_binding_set("", "exec", "") == false );
	UT_VERIFY( compositor_binding_set("Super+Q", "close-window") );

	Db db;
	UT_VERIFY( db.open("", Db::user_path()) );
	bool found = false;
	for(const Db::Binding &b : db.bindings())
		if(b.combo == "Super+L" && b.action == "exec" && b.arg == "ede-screen-lock") found = true;
	UT_VERIFY( found );
	db.close();

	UT_VERIFY( compositor_binding_remove("Super+Q") );
	UT_VERIFY( db.open("", Db::user_path()) );
	for(const Db::Binding &b : db.bindings())
		UT_VERIFY( b.combo != "Super+Q" );
	db.close();

	std::string cmd = std::string("rm -rf ") + dir;
	if(system(cmd.c_str()) != 0) { }
}

/*
 * D-BUS stuff
 * Copyright (c) 2008-2026 edelib authors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with this library. If not, see <http://www.gnu.org/licenses/>.
 */

/*
 * EdbusMessage keeps the header fields and the content (a list of EdbusData) by itself; it is
 * turned into a sd-bus message only when EdbusConnection sends it, because sd-bus creates
 * messages on a connection. A received message keeps a reference to the sd-bus message, which
 * is needed to create a reply to it.
 */

#include <stdint.h>
#include <string.h>
#include <string>

#include <systemd/sd-bus.h>

#include <edelib/EdbusMessage.h>
#include <edelib/EdbusDict.h>
#include <edelib/EdbusList.h>
#include <edelib/Debug.h>

namespace edelib {

struct EdbusMessageImpl {
	uint8_t     type;   /* SD_BUS_MESSAGE_* or 0 */
	std::string path, interface, member, destination, sender;
	std::string error_name, error_message;

	/* signature of a received message, or computed on demand for an outgoing one */
	mutable std::string signature;

	sd_bus_message *received;  /* the message this one was made from */
	sd_bus_message *reply_to;  /* the method call a reply answers */

	EdbusMessageImpl() : type(0), received(NULL), reply_to(NULL) { }
	~EdbusMessageImpl() {
		sd_bus_message_unref(received);
		sd_bus_message_unref(reply_to);
	}
};

/* ------------------------------------------------------------------ signatures */

static char type_char(EdbusDataType t) {
	switch(t) {
		case EDBUS_TYPE_BYTE:        return SD_BUS_TYPE_BYTE;
		case EDBUS_TYPE_BOOL:        return SD_BUS_TYPE_BOOLEAN;
		case EDBUS_TYPE_INT16:       return SD_BUS_TYPE_INT16;
		case EDBUS_TYPE_UINT16:      return SD_BUS_TYPE_UINT16;
		case EDBUS_TYPE_INT32:       return SD_BUS_TYPE_INT32;
		case EDBUS_TYPE_UINT32:      return SD_BUS_TYPE_UINT32;
		case EDBUS_TYPE_INT64:       return SD_BUS_TYPE_INT64;
		case EDBUS_TYPE_UINT64:      return SD_BUS_TYPE_UINT64;
		case EDBUS_TYPE_DOUBLE:      return SD_BUS_TYPE_DOUBLE;
		case EDBUS_TYPE_STRING:      return SD_BUS_TYPE_STRING;
		case EDBUS_TYPE_OBJECT_PATH: return SD_BUS_TYPE_OBJECT_PATH;
		case EDBUS_TYPE_VARIANT:     return SD_BUS_TYPE_VARIANT;
		case EDBUS_TYPE_ARRAY:       return SD_BUS_TYPE_ARRAY;
		case EDBUS_TYPE_STRUCT:      return SD_BUS_TYPE_STRUCT;
		case EDBUS_TYPE_DICT:        return SD_BUS_TYPE_DICT_ENTRY;
		case EDBUS_TYPE_INVALID:     return 0;
	}

	return 0;
}

static EdbusDataType edbus_type(char c) {
	switch(c) {
		case SD_BUS_TYPE_BYTE:        return EDBUS_TYPE_BYTE;
		case SD_BUS_TYPE_BOOLEAN:     return EDBUS_TYPE_BOOL;
		case SD_BUS_TYPE_INT16:       return EDBUS_TYPE_INT16;
		case SD_BUS_TYPE_UINT16:      return EDBUS_TYPE_UINT16;
		case SD_BUS_TYPE_INT32:       return EDBUS_TYPE_INT32;
		case SD_BUS_TYPE_UINT32:      return EDBUS_TYPE_UINT32;
		case SD_BUS_TYPE_INT64:       return EDBUS_TYPE_INT64;
		case SD_BUS_TYPE_UINT64:      return EDBUS_TYPE_UINT64;
		case SD_BUS_TYPE_DOUBLE:      return EDBUS_TYPE_DOUBLE;
		case SD_BUS_TYPE_STRING:      return EDBUS_TYPE_STRING;
		case SD_BUS_TYPE_OBJECT_PATH: return EDBUS_TYPE_OBJECT_PATH;
		default:                      return EDBUS_TYPE_INVALID;
	}
}

/*
 * Signature of one value. Containers take the signature of their first element (D-Bus arrays
 * and dicts are homogeneous); an empty array is described by its element type when it is known.
 * Returns false when the value can not be described (an empty dict or untyped empty array).
 */
static bool build_signature(const EdbusData& data, std::string& sig) {
	if(data.is_dict()) {
		EdbusDict dd = data.to_dict();
		if(dd.size() < 1) return false;

		EdbusDict::const_iterator it = dd.begin();
		sig += SD_BUS_TYPE_ARRAY;
		sig += SD_BUS_TYPE_DICT_ENTRY_BEGIN;
		sig += type_char((*it).key.type());
		if(!build_signature((*it).value, sig)) return false;
		sig += SD_BUS_TYPE_DICT_ENTRY_END;
		return true;
	}

	if(data.is_array()) {
		EdbusList arr = data.to_array();

		if(arr.size() < 1) {
			char c = type_char(arr.value_type());
			if(!c) return false;
			sig += SD_BUS_TYPE_ARRAY;
			sig += c;
			return true;
		}

		sig += SD_BUS_TYPE_ARRAY;
		return build_signature(*arr.begin(), sig);
	}

	if(data.is_struct()) {
		EdbusList s = data.to_struct();
		if(s.size() < 1) return false;

		sig += SD_BUS_TYPE_STRUCT_BEGIN;
		for(EdbusList::const_iterator it = s.begin(); it != s.end(); ++it)
			if(!build_signature(*it, sig)) return false;
		sig += SD_BUS_TYPE_STRUCT_END;
		return true;
	}

	char c = type_char(data.type());
	if(!c) return false;
	sig += c;
	return true;
}

/* ------------------------------------------------------------------ writing */

static int append_data(sd_bus_message *m, const EdbusData& data);

static int append_basic(sd_bus_message *m, const EdbusData& data) {
	switch(data.type()) {
		case EDBUS_TYPE_BYTE:   { uint8_t v = data.to_byte();   return sd_bus_message_append_basic(m, 'y', &v); }
		case EDBUS_TYPE_BOOL:   { int v = data.to_bool() ? 1 : 0; return sd_bus_message_append_basic(m, 'b', &v); }
		case EDBUS_TYPE_INT16:  { int16_t v = data.to_int16();  return sd_bus_message_append_basic(m, 'n', &v); }
		case EDBUS_TYPE_UINT16: { uint16_t v = data.to_uint16(); return sd_bus_message_append_basic(m, 'q', &v); }
		case EDBUS_TYPE_INT32:  { int32_t v = data.to_int32();  return sd_bus_message_append_basic(m, 'i', &v); }
		case EDBUS_TYPE_UINT32: { uint32_t v = data.to_uint32(); return sd_bus_message_append_basic(m, 'u', &v); }
		case EDBUS_TYPE_INT64:  { int64_t v = data.to_int64();  return sd_bus_message_append_basic(m, 'x', &v); }
		case EDBUS_TYPE_UINT64: { uint64_t v = data.to_uint64(); return sd_bus_message_append_basic(m, 't', &v); }
		case EDBUS_TYPE_DOUBLE: { double v = data.to_double();  return sd_bus_message_append_basic(m, 'd', &v); }
		/* sd-bus takes strings and object paths directly, not a pointer to them */
		case EDBUS_TYPE_STRING: return sd_bus_message_append_basic(m, 's', data.to_string());
		case EDBUS_TYPE_OBJECT_PATH: {
			EdbusObjectPath op = data.to_object_path();
			return sd_bus_message_append_basic(m, 'o', op.path());
		}
		default:
			E_ASSERT(0 && "Got type as basic but it isn't");
			return -EINVAL;
	}
}

static int append_dict(sd_bus_message *m, const EdbusData& data) {
	EdbusDict dict = data.to_dict();

	/* an empty dict has no type to describe it: it is skipped, as it always was */
	if(dict.size() < 1) return 0;

	std::string sig;
	if(!build_signature(data, sig)) return -EINVAL;

	/* sig is "a{KV}": the array holds "{KV}" and every entry "KV" */
	std::string entry = sig.substr(1), kv = sig.substr(2, sig.size() - 3);

	int r = sd_bus_message_open_container(m, SD_BUS_TYPE_ARRAY, entry.c_str());
	if(r < 0) return r;

	for(EdbusDict::const_iterator it = dict.begin(); it != dict.end(); ++it) {
		if((r = sd_bus_message_open_container(m, SD_BUS_TYPE_DICT_ENTRY, kv.c_str())) < 0) return r;
		if((r = append_basic(m, (*it).key)) < 0) return r;
		if((r = append_data(m, (*it).value)) < 0) return r;
		if((r = sd_bus_message_close_container(m)) < 0) return r;
	}

	return sd_bus_message_close_container(m);
}

static int append_array(sd_bus_message *m, const EdbusData& data) {
	std::string sig;

	/* untyped empty arrays can not be described: skipped, as they always were */
	if(!build_signature(data, sig)) return 0;

	int r = sd_bus_message_open_container(m, SD_BUS_TYPE_ARRAY, sig.c_str() + 1);
	if(r < 0) return r;

	EdbusList arr = data.to_array();
	for(EdbusList::const_iterator it = arr.begin(); it != arr.end(); ++it)
		if((r = append_data(m, *it)) < 0) return r;

	return sd_bus_message_close_container(m);
}

static int append_struct(sd_bus_message *m, const EdbusData& data) {
	std::string sig;
	if(!build_signature(data, sig)) return 0;

	/* sd-bus wants the contents of the struct, without the parentheses */
	std::string contents = sig.substr(1, sig.size() - 2);
	int r = sd_bus_message_open_container(m, SD_BUS_TYPE_STRUCT, contents.c_str());
	if(r < 0) return r;

	EdbusList s = data.to_struct();
	for(EdbusList::const_iterator it = s.begin(); it != s.end(); ++it)
		if((r = append_data(m, *it)) < 0) return r;

	return sd_bus_message_close_container(m);
}

static int append_variant(sd_bus_message *m, const EdbusData& data) {
	EdbusVariant var = data.to_variant();
	if(!var.value.is_valid()) return 0;

	std::string sig;
	if(!build_signature(var.value, sig)) return -EINVAL;

	int r = sd_bus_message_open_container(m, SD_BUS_TYPE_VARIANT, sig.c_str());
	if(r < 0) return r;
	if((r = append_data(m, var.value)) < 0) return r;
	return sd_bus_message_close_container(m);
}

static int append_data(sd_bus_message *m, const EdbusData& data) {
	if(EdbusData::basic_type(data)) return append_basic(m, data);
	if(data.is_dict())               return append_dict(m, data);
	if(data.is_array())              return append_array(m, data);
	if(data.is_struct())             return append_struct(m, data);
	if(data.is_variant())            return append_variant(m, data);

	E_WARNING(E_STRLOC ": Unable to send data of type %i\n", data.type());
	return -EINVAL;
}

/* ------------------------------------------------------------------ reading */

static int read_data(sd_bus_message *m, char type, const char *contents, EdbusData& data);

/* reads the next value of the current container; returns 0 at its end */
static int read_next(sd_bus_message *m, EdbusData& data) {
	char type;
	const char *contents;

	int r = sd_bus_message_peek_type(m, &type, &contents);
	if(r <= 0) return r;

	r = read_data(m, type, contents, data);
	return r < 0 ? r : 1;
}

static int read_data(sd_bus_message *m, char type, const char *contents, EdbusData& data) {
	int r;

	switch(type) {
		case SD_BUS_TYPE_BYTE:   { uint8_t v;  r = sd_bus_message_read_basic(m, type, &v); data = EdbusData::from_byte(v);   return r; }
		case SD_BUS_TYPE_BOOLEAN:{ int v;      r = sd_bus_message_read_basic(m, type, &v); data = EdbusData::from_bool(v != 0); return r; }
		case SD_BUS_TYPE_INT16:  { int16_t v;  r = sd_bus_message_read_basic(m, type, &v); data = EdbusData::from_int16(v);  return r; }
		case SD_BUS_TYPE_UINT16: { uint16_t v; r = sd_bus_message_read_basic(m, type, &v); data = EdbusData::from_uint16(v); return r; }
		case SD_BUS_TYPE_INT32:  { int32_t v;  r = sd_bus_message_read_basic(m, type, &v); data = EdbusData::from_int32(v);  return r; }
		case SD_BUS_TYPE_UINT32: { uint32_t v; r = sd_bus_message_read_basic(m, type, &v); data = EdbusData::from_uint32(v); return r; }
		case SD_BUS_TYPE_INT64:  { int64_t v;  r = sd_bus_message_read_basic(m, type, &v); data = EdbusData::from_int64(v);  return r; }
		case SD_BUS_TYPE_UINT64: { uint64_t v; r = sd_bus_message_read_basic(m, type, &v); data = EdbusData::from_uint64(v); return r; }
		case SD_BUS_TYPE_DOUBLE: { double v;   r = sd_bus_message_read_basic(m, type, &v); data = EdbusData::from_double(v);  return r; }
		case SD_BUS_TYPE_STRING:
		case SD_BUS_TYPE_SIGNATURE: {
			const char *v = NULL;
			r = sd_bus_message_read_basic(m, type, &v);
			data = EdbusData::from_string(v ? v : "");
			return r;
		}
		case SD_BUS_TYPE_OBJECT_PATH: {
			const char *v = NULL;
			r = sd_bus_message_read_basic(m, type, &v);
			data = EdbusData::from_object_path(EdbusObjectPath(v ? v : "/"));
			return r;
		}
		case SD_BUS_TYPE_UNIX_FD: {
			/* not representable: read as the descriptor number */
			int v;
			r = sd_bus_message_read_basic(m, type, &v);
			data = EdbusData::from_int32(v);
			return r;
		}
		case SD_BUS_TYPE_VARIANT: {
			EdbusVariant var;
			if((r = sd_bus_message_enter_container(m, type, contents)) < 0) return r;
			if((r = read_next(m, var.value)) < 0) return r;
			data = EdbusData::from_variant(var);
			return sd_bus_message_exit_container(m);
		}
		case SD_BUS_TYPE_STRUCT: {
			EdbusList s = EdbusList::create_struct();
			EdbusData v;
			if((r = sd_bus_message_enter_container(m, type, contents)) < 0) return r;
			while((r = read_next(m, v)) > 0)
				s.append(v);
			if(r < 0) return r;
			data = EdbusData::from_struct(s);
			return sd_bus_message_exit_container(m);
		}
		case SD_BUS_TYPE_ARRAY: {
			if((r = sd_bus_message_enter_container(m, type, contents)) < 0) return r;

			if(contents[0] == SD_BUS_TYPE_DICT_ENTRY_BEGIN) {
				/* "{KV}" holds entries of "KV" */
				std::string kv(contents + 1, strlen(contents) - 2);
				EdbusDict dict;
				EdbusData key, value;

				while((r = sd_bus_message_enter_container(m, SD_BUS_TYPE_DICT_ENTRY, kv.c_str())) > 0) {
					if((r = read_next(m, key)) < 0) return r;
					if((r = read_next(m, value)) < 0) return r;
					dict.append(key, value);
					if((r = sd_bus_message_exit_container(m)) < 0) return r;
				}
				if(r < 0) return r;

				data = EdbusData::from_dict(dict);
				return sd_bus_message_exit_container(m);
			}

			/* keep the element type of arrays of basic types, so empty ones can be sent again */
			EdbusDataType et = contents[1] == '\0' ? edbus_type(contents[0]) : EDBUS_TYPE_INVALID;
			EdbusList arr = (et != EDBUS_TYPE_INVALID) ? EdbusList::create_array(et) : EdbusList::create_array();
			EdbusData v;

			while((r = read_next(m, v)) > 0)
				arr.append(v);
			if(r < 0) return r;

			data = EdbusData::from_array(arr);
			return sd_bus_message_exit_container(m);
		}
		default:
			E_WARNING(E_STRLOC ": Got unknown D-Bus type '%c'\n", type);
			return sd_bus_message_skip(m, NULL);
	}
}

/* ------------------------------------------------------------------ EdbusMessage */

EdbusMessage::~EdbusMessage() {
	delete dm;
}

/* a fresh header for a new message */
static EdbusMessageImpl *new_impl(EdbusMessageImpl *&dm, std::list<EdbusData>& content) {
	delete dm;
	dm = new EdbusMessageImpl;
	content.clear();
	return dm;
}

static void set(std::string& field, const char *v) {
	field = v ? v : "";
}

static const char *get(const std::string& field) {
	return field.empty() ? NULL : field.c_str();
}

void EdbusMessage::from_sd_message(sd_bus_message *m) {
	new_impl(dm, msg_content);
	E_RETURN_IF_FAIL(m != NULL);

	dm->received = sd_bus_message_ref(m);
	sd_bus_message_get_type(m, &dm->type);

	set(dm->path, sd_bus_message_get_path(m));
	set(dm->interface, sd_bus_message_get_interface(m));
	set(dm->member, sd_bus_message_get_member(m));
	set(dm->destination, sd_bus_message_get_destination(m));
	set(dm->sender, sd_bus_message_get_sender(m));
	set(dm->signature, sd_bus_message_get_signature(m, 1));

	const sd_bus_error *e = sd_bus_message_get_error(m);
	if(e) {
		set(dm->error_name, e->name);
		set(dm->error_message, e->message);
	}

	if(sd_bus_message_rewind(m, 1) < 0)
		return;

	EdbusData d;
	int r;
	while((r = read_next(m, d)) > 0)
		msg_content.push_back(d);

	if(r < 0)
		E_WARNING(E_STRLOC ": Unable to read the message: %s\n", strerror(-r));
}

int EdbusMessage::to_sd_message(sd_bus *bus, sd_bus_message **ret) const {
	E_RETURN_VAL_IF_FAIL(dm != NULL, -EINVAL);

	sd_bus_message *m = NULL;
	int r;

	switch(dm->type) {
		case SD_BUS_MESSAGE_SIGNAL:
			r = sd_bus_message_new_signal(bus, &m, dm->path.c_str(), dm->interface.c_str(), dm->member.c_str());
			if(r >= 0 && !dm->destination.empty())
				r = sd_bus_message_set_destination(m, dm->destination.c_str());
			break;
		case SD_BUS_MESSAGE_METHOD_CALL:
			r = sd_bus_message_new_method_call(bus, &m, get(dm->destination), dm->path.c_str(),
			                                   get(dm->interface), dm->member.c_str());
			break;
		case SD_BUS_MESSAGE_METHOD_RETURN:
			if(!dm->reply_to) return -EINVAL;
			r = sd_bus_message_new_method_return(dm->reply_to, &m);
			break;
		case SD_BUS_MESSAGE_METHOD_ERROR:
			if(!dm->reply_to) return -EINVAL;
			r = sd_bus_message_new_method_errorf(dm->reply_to, &m, dm->error_name.c_str(), "%s",
			                                     dm->error_message.c_str());
			break;
		default:
			return -EINVAL;
	}

	if(r < 0) {
		sd_bus_message_unref(m);
		return r;
	}

	for(const_iterator it = begin(); it != end(); ++it) {
		if((r = append_data(m, *it)) < 0) {
			sd_bus_message_unref(m);
			return r;
		}
	}

	*ret = m;
	return 0;
}

void EdbusMessage::create_signal(const char* pth, const char* iface, const char* n) {
	new_impl(dm, msg_content)->type = SD_BUS_MESSAGE_SIGNAL;
	set(dm->path, pth);
	set(dm->interface, iface);
	set(dm->member, n);
}

void EdbusMessage::create_method_call(const char* service, const char* pth, const char* iface, const char* method) {
	new_impl(dm, msg_content)->type = SD_BUS_MESSAGE_METHOD_CALL;
	set(dm->destination, service);
	set(dm->path, pth);
	set(dm->interface, iface);
	set(dm->member, method);
}

/* replying_to must be a received method call */
static sd_bus_message *call_of(const EdbusMessage& replying_to, const EdbusMessageImpl *impl) {
	(void)replying_to;
	if(!impl || !impl->received) {
		E_WARNING(E_STRLOC ": Can only reply to a received message\n");
		return NULL;
	}
	return sd_bus_message_ref(impl->received);
}

void EdbusMessage::create_reply(const EdbusMessage& replying_to) {
	sd_bus_message *call = call_of(replying_to, replying_to.dm);
	new_impl(dm, msg_content)->type = SD_BUS_MESSAGE_METHOD_RETURN;
	dm->reply_to = call;
}

void EdbusMessage::create_error_reply(const EdbusMessage& replying_to, const char* errmsg) {
	sd_bus_message *call = call_of(replying_to, replying_to.dm);
	new_impl(dm, msg_content)->type = SD_BUS_MESSAGE_METHOD_ERROR;
	dm->reply_to = call;
	dm->error_name = SD_BUS_ERROR_FAILED;
	set(dm->error_message, errmsg);
}

void EdbusMessage::clear_all(void) {
	delete dm;
	dm = NULL;
	msg_content.clear();
}

bool EdbusMessage::is_signal(void) {
	return dm && dm->type == SD_BUS_MESSAGE_SIGNAL;
}

bool EdbusMessage::is_method_call(void) {
	return dm && dm->type == SD_BUS_MESSAGE_METHOD_CALL;
}

bool EdbusMessage::is_error_reply(const char* errmsg) {
	return dm && dm->type == SD_BUS_MESSAGE_METHOD_ERROR && errmsg && dm->error_name == errmsg;
}

void EdbusMessage::path(const char* np)        { if(dm) set(dm->path, np); }
const char* EdbusMessage::path(void) const     { return dm ? get(dm->path) : NULL; }

void EdbusMessage::interface(const char* ni)   { if(dm) set(dm->interface, ni); }
const char* EdbusMessage::interface(void) const { return dm ? get(dm->interface) : NULL; }

void EdbusMessage::destination(const char* nd) { if(dm) set(dm->destination, nd); }
const char* EdbusMessage::destination(void) const { return dm ? get(dm->destination) : NULL; }

void EdbusMessage::member(const char* nm)      { if(dm) set(dm->member, nm); }
const char* EdbusMessage::member(void) const   { return dm ? get(dm->member) : NULL; }

/* the bus sets the sender of the messages we send; this only changes the stored value */
void EdbusMessage::sender(const char* ns)      { if(dm) set(dm->sender, ns); }
const char* EdbusMessage::sender(void) const   { return dm ? get(dm->sender) : NULL; }

const char* EdbusMessage::signature(void) const {
	if(!dm)
		return NULL;

	if(!dm->received) {
		dm->signature.clear();
		for(const_iterator it = begin(); it != end(); ++it)
			build_signature(*it, dm->signature);
	}

	return dm->signature.c_str();
}

}

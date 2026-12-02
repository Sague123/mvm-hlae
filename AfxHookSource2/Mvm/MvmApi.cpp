#include "stdafx.h"

#include "MvmApi.h"

#include "../WrpConsole.h"
#include "../../shared/AfxConsole.h"

#include <exception>
#include <map>
#include <mutex>

namespace Mvm {

namespace {

struct Entry {
	std::string help;
	CallHandler handler;
};

// Function-local statics: safe to use from other translation units' static initializers.
std::map<std::string, Entry>& Registry() {
	static std::map<std::string, Entry> registry;
	return registry;
}

std::vector<std::string>& Features() {
	static std::vector<std::string> features;
	return features;
}

std::recursive_mutex& Lock() {
	static std::recursive_mutex lock;
	return lock;
}

Json ErrorJson(const std::string& message) {
	Json j = Json::Object();
	j.Set("error", message);
	return j;
}

} // namespace

void RegisterCall(const char* name, const char* help, CallHandler handler) {
	std::lock_guard<std::recursive_mutex> guard(Lock());
	Registry()[name] = Entry{help ? help : "", std::move(handler)};
}

bool Call(const std::string& name, const std::string& argsJson, std::string& result) {
	CallHandler handler;
	{
		std::lock_guard<std::recursive_mutex> guard(Lock());
		auto it = Registry().find(name);
		if (it == Registry().end()) return false;
		handler = it->second.handler;
	}

	Json args;
	std::string parseError;
	if (!Json::Parse(argsJson, args, &parseError)) {
		result = ErrorJson("bad args JSON: " + parseError).Dump();
		return true;
	}

	try {
		result = handler(args).Dump();
	} catch (const std::exception& e) {
		result = ErrorJson(e.what()).Dump();
	} catch (...) {
		result = ErrorJson("unknown error").Dump();
	}
	return true;
}

std::vector<CallInfo> ListCalls() {
	std::lock_guard<std::recursive_mutex> guard(Lock());
	std::vector<CallInfo> out;
	for (const auto& kv : Registry()) out.push_back(CallInfo{kv.first, kv.second.help});
	return out;
}

void RegisterFeature(const char* feature) {
	std::lock_guard<std::recursive_mutex> guard(Lock());
	for (const auto& f : Features()) if (f == feature) return;
	Features().push_back(feature);
}

std::vector<std::string> ListFeatures() {
	std::lock_guard<std::recursive_mutex> guard(Lock());
	return Features();
}

} // namespace Mvm

// ---------------------------------------------------------------------------
// Built-in calls
// ---------------------------------------------------------------------------

MVM_CALL(version, "Fork name, version, compiled-in features and calls") {
	(void)args;
	Mvm::Json j = Mvm::Json::Object();
	j.Set("fork", "mvm-hlae");
	j.Set("version", MVM_HLAE_VERSION);
	Mvm::Json features = Mvm::Json::Array();
	for (const auto& f : Mvm::ListFeatures()) features.Push(f);
	j.Set("features", features);
	Mvm::Json calls = Mvm::Json::Array();
	for (const auto& c : Mvm::ListCalls()) calls.Push(c.name);
	j.Set("calls", calls);
	return j;
}

MVM_CALL(echo, "Returns its arguments (API self-test)") {
	return args;
}

// ---------------------------------------------------------------------------
// FFI for mirv-script (lib/afx_hook_source2): mirv.mvmCall(name, argsJson)
// ---------------------------------------------------------------------------

// Returns nullptr if the call is unknown. The string stays valid until the next call on this thread.
extern "C" const char* afx_hook_source2_mvm_call(const char* name, const char* argsJson) {
	thread_local std::string result;
	if (!name) return nullptr;
	if (!Mvm::Call(name, argsJson ? argsJson : "", result)) return nullptr;
	return result.c_str();
}

// ---------------------------------------------------------------------------
// Console
// ---------------------------------------------------------------------------

CON_COMMAND(mvm_native, "mvm-hlae native module: version, list, call <name> [argsJson]") {
	const int argc = args->ArgC();
	const char* cmd0 = args->ArgV(0);

	if (2 <= argc && 0 == _stricmp(args->ArgV(1), "list")) {
		for (const auto& c : Mvm::ListCalls()) advancedfx::Message("%s - %s\n", c.name.c_str(), c.help.c_str());
		return;
	}

	if (3 <= argc && 0 == _stricmp(args->ArgV(1), "call")) {
		std::string json;
		for (int i = 3; i < argc; ++i) {
			if (3 < i) json.push_back(' ');
			json.append(args->ArgV(i));
		}
		std::string result;
		if (!Mvm::Call(args->ArgV(2), json, result)) {
			advancedfx::Warning("Unknown call: %s (see %s list)\n", args->ArgV(2), cmd0);
			return;
		}
		advancedfx::Message("%s\n", result.c_str());
		return;
	}

	std::string features;
	for (const auto& f : Mvm::ListFeatures()) {
		if (!features.empty()) features.append(", ");
		features.append(f);
	}
	advancedfx::Message(
		"mvm-hlae %s (cs2-mvm-tool native module)\n"
		"Features: %s\n"
		"%s list - list native calls\n"
		"%s call <name> [argsJson] - run a native call, e.g. %s call echo {\"a\":1}\n",
		MVM_HLAE_VERSION, features.empty() ? "-" : features.c_str(), cmd0, cmd0, cmd0);
}

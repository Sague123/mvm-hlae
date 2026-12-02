#pragma once
// mvm-hlae: native API of the cs2-mvm-tool fork.
//
// Every native feature registers named calls here. mirv-script reaches them through one function,
// mirv.mvmCall(name, argsJson) -> resultJson | undefined, so new features need no Rust changes.
// The console reaches them through `mvm_native call <name> [argsJson]`.

#include "MvmJson.h"

#include <functional>
#include <string>
#include <vector>

namespace Mvm {

#define MVM_HLAE_VERSION "0.1.0"

// Throwing std::exception from a handler turns into {"error": "..."}.
typedef std::function<Json(const Json& args)> CallHandler;

struct CallInfo {
	std::string name;
	std::string help;
};

// Register at static-init time (see MVM_CALL below) or from a feature's init.
void RegisterCall(const char* name, const char* help, CallHandler handler);

// Returns false if no such call is registered. result is the handler's JSON or {"error": ...}.
bool Call(const std::string& name, const std::string& argsJson, std::string& result);

std::vector<CallInfo> ListCalls();

// Names of native features compiled in (reported by the "version" call).
void RegisterFeature(const char* feature);
std::vector<std::string> ListFeatures();

struct AutoRegisterCall {
	AutoRegisterCall(const char* name, const char* help, CallHandler handler) { RegisterCall(name, help, std::move(handler)); }
};

} // namespace Mvm

// MVM_CALL(lens_set, "Set lens values") { ... return Mvm::Json(...); }
#define MVM_CALL(ident, help)                                                                      \
	static Mvm::Json mvm_call_##ident(const Mvm::Json& args);                                       \
	static Mvm::AutoRegisterCall mvm_call_reg_##ident(#ident, help, &mvm_call_##ident);              \
	static Mvm::Json mvm_call_##ident(const Mvm::Json& args)

/* wasm_main.cpp
 *
 * WASM entry point for praat-wasm.
 * Initializes Praat in library/batch mode and registers all phonetic commands.
 * This replaces main/main_Praat.cpp for the WASM build.
 *
 * Copyright (C) 2026 praat-wasm contributors
 * Licensed under the GNU General Public License v3+.
 */

#include "../sys/praatP.h"
#include "../main/main_Praat.h"
#include "../sys/ManPages.h"
#include "../fon/praat_uvafon_init.h"
#include "../sys/praat_script.h"
#include "../sys/Interpreter.h"
#include "../melder/melder_console.h"

#include <emscripten/bind.h>
#include <emscripten/val.h>

#include <string>
#include <cstring>
#include <unordered_set>

/*
	Initialize the Praat library.
	Must be called once before any other operations.
*/
static bool g_initialized = false;

void wasm_praatlib_init () {
	if (g_initialized)
		return;
	praatlib_init ();
	Melder_setAppVersion (U"" stringize (PRAAT_VERSION_STR), PRAAT_VERSION_NUM);
	Melder_setAppDate (PRAAT_YEAR, PRAAT_MONTH, PRAAT_DAY);
	// This build has only an isolated in-memory filesystem, no host mounts.
	Melder_setTrustProc ([] (void *interpreter, conststring32 action) {
		if (str32nequ (action, U"save ", 5) || str32nequ (action, U"append ", 7))
			return;
		MelderTrust::_defaultProc (interpreter, action);
	});
	/*
		praatlib_init does not call MelderConsole_init(), so Melder_stdout
		and Melder_stderr are null. We need them for script output.
	*/
	MelderConsole_init ();
	/*
		praatlib_init does not create manPages, but praat_uvafon_init
		uses INCLUDE_MANPAGES macros that add pages to theCurrentPraatApplication -> manPages.
		We must create it here to avoid a null-pointer crash.
	*/
	theCurrentPraatApplication -> manPages = ManPages_create ().releaseToAmbiguousOwner();
	praat_uvafon_init ();
	g_initialized = true;
}

/*
	The FORM macro registers its callbacks during static initialization. Use a
	function-local static to avoid depending on translation unit initialization
	order. Unlike DIRECT or script callbacks, FORM callbacks support metadata
	requests via UiForm_info, before any selection-dependent SET or DO code.
*/
static std::unordered_set<UiCallback>& formCallbacks () {
	static std::unordered_set<UiCallback> callbacks;
	return callbacks;
}

bool praat_wasm_registerForm (UiCallback callback) {
	return formCallbacks ().insert (callback).second;
}

static UiForm capturedForm = nullptr;   // borrowed from the callback's static autoUiForm

void praat_wasm_captureForm (UiForm form) {
	capturedForm = form;
}

static void appendJsonString (std::string& out, conststring32 value) {
	out += '"';
	if (value) {
		constexpr char digits [] = "0123456789abcdef";
		autostring8 utf8 = Melder_32to8 (value);
		for (const char *p = utf8.get (); *p; ++ p) {
			const unsigned char c = *p;
			if (c < 0x20) {
				out += "\\u00";
				out += digits [c >> 4];
				out += digits [c & 15];
			} else {
				if (c == '"' || c == '\\')
					out += '\\';
				out += *p;
			}
		}
	}
	out += '"';
}

static const char *fieldTypeName (_kUiField_type type) {
	using Type = _kUiField_type;
	switch (type) {
		case Type::REAL_: return "real";
		case Type::REAL_OR_UNDEFINED_: return "real_or_undefined";
		case Type::NONNEGATIVE_: return "nonnegative";
		case Type::POSITIVE_: return "positive";
		case Type::INTEGER_: return "integer";
		case Type::NATURAL0_: return "natural0";
		case Type::NATURAL1_: return "natural1";
		case Type::WORD_: return "word";
		case Type::SENTENCE_: return "sentence";
		case Type::COLOUR_: return "colour";
		case Type::CHANNEL_: return "channel";
		case Type::HEADING_: return "heading";
		case Type::COMMENT_: return "comment";
		case Type::CAPTION_: return "caption";
		case Type::TEXT_: return "text";
		case Type::FORMULA_: return "formula";
		case Type::INFILE_: return "infile";
		case Type::OUTFILE_: return "outfile";
		case Type::FOLDER_: return "folder";
		case Type::REALVECTOR_: return "realvector";
		case Type::NONNEGATIVEVECTOR_: return "nonnegativevector";
		case Type::POSITIVEVECTOR_: return "positivevector";
		case Type::INTEGERVECTOR_: return "integervector";
		case Type::NATURAL0VECTOR_: return "natural0vector";
		case Type::NATURAL1VECTOR_: return "natural1vector";
		case Type::REALMATRIX_: return "realmatrix";
		case Type::STRINGARRAY_: return "stringarray";
		case Type::BOOLEAN_: return "boolean";
		case Type::CHOICE_: return "choice";
		case Type::OPTIONMENU_: return "optionmenu";
		case Type::LIST_: return "list";
	}
	return "unknown";
}

static void appendFields (std::string& out, UiForm form) {
	using Type = _kUiField_type;
	out += ",\"fields\":[";
	for (int i = 1; i <= form -> numberOfFields; ++ i) {
		UiField field = form -> field [i].get ();
		const auto type = field -> type;
		if (i > 1)
			out += ',';
		out += "{\"type\":\"";
		out += fieldTypeName (type);
		out += "\",\"label\":";
		appendJsonString (out, _kUiField_type_isComment (type) ?
				field -> stringValue.get () : field -> labelText.get ());
		if (type == Type::BOOLEAN_) {
			out += field -> integerDefaultValue ? ",\"default\":true" : ",\"default\":false";
		} else if (type == Type::STRINGARRAY_) {
			constSTRVEC strings = field -> stringArrayDefaultValue.get ();
			out += ",\"default\":[";
			for (integer j = 1; j <= strings.size; ++ j) {
				if (j > 1)
					out += ',';
				appendJsonString (out, strings [j]);
			}
			out += ']';
		} else if (type == Type::CHOICE_ || type == Type::OPTIONMENU_ || type == Type::LIST_) {
			out += ",\"options\":[";
			const integer size = type == Type::LIST_ ? field -> strings.size : field -> options.size;
			conststring32 defaultOption = nullptr;
			for (integer j = 1; j <= size; ++ j) {
				conststring32 option = type == Type::LIST_ ?
						field -> strings [j] : field -> options.at [j] -> name.get ();
				if (j > 1)
					out += ',';
				appendJsonString (out, option);
				if (j == field -> integerDefaultValue)
					defaultOption = option;
			}
			out += "],\"default\":";
			appendJsonString (out, defaultOption);
		} else if (field -> stringDefaultValue) {
			// Keep the exact native text, including units or parenthesized hints.
			out += ",\"default\":";
			appendJsonString (out, field -> stringDefaultValue.get ());
		}
		out += '}';
	}
	out += ']';
}

std::string wasm_commandRegistry () {
	wasm_praatlib_init ();
	std::string out = "{\"version\":1,\"actions\":[";
	for (integer i = 1; i <= praat_getNumberOfActions (); ++ i) {
		Praat_Command action = praat_getAction (i);
		if (i > 1)
			out += ',';
		out += "{\"id\":" + std::to_string (i) + ",\"title\":";
		appendJsonString (out, action -> title.get ());
		out += ",\"depth\":" + std::to_string (action -> depth) + ",\"requirements\":[";
		bool first = true;
		auto requirement = [&] (ClassInfo klass, integer count) {
			if (! klass)
				return;
			if (! first)
				out += ',';
			first = false;
			out += "{\"type\":";
			appendJsonString (out, klass == classDaata ? U"Data" : klass -> className);
			out += ",\"count\":" + std::to_string (count) + '}';
		};
		requirement (action -> class1, action -> n1);
		requirement (action -> class2, action -> n2);
		requirement (action -> class3, action -> n3);
		requirement (action -> class4, action -> n4);
		out += "],\"callback\":";
		appendJsonString (out, action -> callback ? action -> nameOfCallback : nullptr);
		out += action -> hidden ? ",\"hidden\":true" : ",\"hidden\":false";
		out += action -> noApi ? ",\"noApi\":true" : ",\"noApi\":false";
		out += action -> forceApi ? ",\"forceApi\":true" : ",\"forceApi\":false";
		out += ",\"deprecated\":" + std::to_string (action -> deprecationYear);
		if (action -> callback && formCallbacks ().count (action -> callback)) {
			capturedForm = nullptr;
			action -> callback (nullptr, -2, nullptr, nullptr, nullptr, action -> title.get (), false, nullptr, nullptr);
			if (capturedForm)
				appendFields (out, capturedForm);
		}
		out += '}';
	}
	out += "]}";
	return out;
}

/*
	Execute a Praat script string.
	Returns the contents of the Info window after execution.
*/
std::string wasm_executeScript (const std::string &scriptText) {
	if (! g_initialized)
		wasm_praatlib_init ();
	try {
		/*
			Clear the info window before executing.
		*/
		Melder_clearInfo ();
		/*
			Convert UTF-8 to Praat's internal char32 string.
		*/
		autostring32 script32 = Melder_8to32_e (scriptText.c_str ());
		/*
			Execute the script.
		*/
		praat_executeScriptFromText (script32.get ());
		/*
			Return the info window contents.
		*/
		conststring32 info = Melder_getInfo ();
		if (info) {
			autostring8 info8 = Melder_32to8 (info);
			return std::string (info8.get ());
		}
		return "";
	} catch (MelderError) {
		/*
			Convert the error to a string and rethrow as a JS exception.
		*/
		conststring32 errorMessage = Melder_getError ();
		std::string msg;
		if (errorMessage) {
			autostring8 msg8 = Melder_32to8 (errorMessage);
			msg = std::string (msg8.get ());
		} else {
			msg = "Unknown Praat error";
		}
		Melder_clearError ();
		throw std::runtime_error (msg);
	}
}

/*
	Get a list of objects currently in the Praat object list.
	Returns a JS-friendly string with one object per line: "id type name".
*/
std::string wasm_listObjects () {
	if (! g_initialized)
		wasm_praatlib_init ();
	std::string result;
	integer n = theCurrentPraatObjects -> n;
	for (integer i = 1; i <= n; i ++) {
		if (theCurrentPraatObjects -> list [i]. isBeingCreated)
			continue;
		const char32 *className = Thing_className (theCurrentPraatObjects -> list [i]. object);
		const char32 *name = theCurrentPraatObjects -> list [i]. name.get ();
		autostring8 class8 = Melder_32to8 (className);
		autostring8 name8 = Melder_32to8 (name ? name : U"");
		result += std::to_string (theCurrentPraatObjects -> list [i]. id);
		result += " ";
		result += class8.get ();
		result += " ";
		result += name8.get ();
		result += "\n";
	}
	return result;
}

/*
	Select an object by its ID.
*/
void wasm_selectObject (int id) {
	if (! g_initialized)
		wasm_praatlib_init ();
	std::string script = "selectObject: " + std::to_string (id) + "\n";
	autostring32 script32 = Melder_8to32_e (script.c_str ());
	praat_executeScriptFromText (script32.get ());
}

/*
	Remove all objects from the Praat object list.
*/
void wasm_removeAllObjects () {
	if (! g_initialized)
		wasm_praatlib_init ();
	praat_executeScriptFromText (Melder_8to32_e (
		"select all\n"
		"if numberOfSelected() > 0\n"
		"  Remove\n"
		"endif\n"
	).get ());
}

/*
	Remove selected objects.
*/
void wasm_removeSelectedObjects () {
	if (! g_initialized)
		wasm_praatlib_init ();
	praat_executeScriptFromText (Melder_8to32_e ("Remove\n").get ());
}

/*
	Read a file from the MEMFS virtual filesystem into the Praat object list.
	The file must have been written to MEMFS first via the JS side.
*/
std::string wasm_readFile (const std::string &path) {
	if (! g_initialized)
		wasm_praatlib_init ();
	try {
		Melder_clearInfo ();
		std::string script = "Read from file: \"" + path + "\"\n";
		autostring32 script32 = Melder_8to32_e (script.c_str ());
		praat_executeScriptFromText (script32.get ());
		conststring32 info = Melder_getInfo ();
		if (info) {
			autostring8 info8 = Melder_32to8 (info);
			return std::string (info8.get ());
		}
		return "";
	} catch (MelderError) {
		conststring32 errorMessage = Melder_getError ();
		std::string msg;
		if (errorMessage) {
			autostring8 msg8 = Melder_32to8 (errorMessage);
			msg = std::string (msg8.get ());
		} else {
			msg = "Unknown Praat error";
		}
		Melder_clearError ();
		throw std::runtime_error (msg);
	}
}

/*
	Execute a single Praat command with arguments on the selected object(s).
	Equivalent to Parselmouth's praat.call().
	commandWithArgs is a Praat command line like: To Pitch... 0 75 600
*/
std::string wasm_call (const std::string &commandWithArgs) {
	if (! g_initialized)
		wasm_praatlib_init ();
	try {
		Melder_clearInfo ();
		autostring32 cmd32 = Melder_8to32_e (commandWithArgs.c_str ());
		praat_executeScriptFromText (cmd32.get ());
		conststring32 info = Melder_getInfo ();
		if (info) {
			autostring8 info8 = Melder_32to8 (info);
			return std::string (info8.get ());
		}
		return "";
	} catch (MelderError) {
		conststring32 errorMessage = Melder_getError ();
		std::string msg;
		if (errorMessage) {
			autostring8 msg8 = Melder_32to8 (errorMessage);
			msg = std::string (msg8.get ());
		} else {
			msg = "Unknown Praat error";
		}
		Melder_clearError ();
		throw std::runtime_error (msg);
	}
}

/*
	Write selected object to a file in MEMFS.
	The file can then be read by the JS side.
*/
void wasm_saveAsText (const std::string &path) {
	if (! g_initialized)
		wasm_praatlib_init ();
	try {
		std::string script = "Save as text file: \"" + path + "\"\n";
		autostring32 script32 = Melder_8to32_e (script.c_str ());
		praat_executeScriptFromText (script32.get ());
	} catch (MelderError) {
		conststring32 errorMessage = Melder_getError ();
		std::string msg;
		if (errorMessage) {
			autostring8 msg8 = Melder_32to8 (errorMessage);
			msg = std::string (msg8.get ());
		} else {
			msg = "Unknown Praat error";
		}
		Melder_clearError ();
		throw std::runtime_error (msg);
	}
}

void wasm_saveAsBinary (const std::string &path) {
	if (! g_initialized)
		wasm_praatlib_init ();
	try {
		std::string script = "Save as binary file: \"" + path + "\"\n";
		autostring32 script32 = Melder_8to32_e (script.c_str ());
		praat_executeScriptFromText (script32.get ());
	} catch (MelderError) {
		conststring32 errorMessage = Melder_getError ();
		std::string msg;
		if (errorMessage) {
			autostring8 msg8 = Melder_32to8 (errorMessage);
			msg = std::string (msg8.get ());
		} else {
			msg = "Unknown Praat error";
		}
		Melder_clearError ();
		throw std::runtime_error (msg);
	}
}

/*
	Get the last error message from Melder's error buffer.
	Useful when exceptions escape C++ try/catch (Emscripten EH limitation).
*/
std::string wasm_getLastError () {
	conststring32 errorMessage = Melder_getError ();
	if (errorMessage) {
		autostring8 msg8 = Melder_32to8 (errorMessage);
		return std::string (msg8.get ());
	}
	return "";
}

/*
	Clear the Melder error buffer.
*/
void wasm_clearError () {
	Melder_clearError ();
}

/*
	Embind bindings: expose all C++ functions to JavaScript.
*/
EMSCRIPTEN_BINDINGS(praat_wasm) {
	emscripten::function ("praatInit", &wasm_praatlib_init);
	emscripten::function ("commandRegistry", &wasm_commandRegistry);
	emscripten::function ("executeScript", &wasm_executeScript);
	emscripten::function ("listObjects", &wasm_listObjects);
	emscripten::function ("selectObject", &wasm_selectObject);
	emscripten::function ("removeAllObjects", &wasm_removeAllObjects);
	emscripten::function ("removeSelectedObjects", &wasm_removeSelectedObjects);
	emscripten::function ("readFile", &wasm_readFile);
	emscripten::function ("call", &wasm_call);
	emscripten::function ("saveAsText", &wasm_saveAsText);
	emscripten::function ("saveAsBinary", &wasm_saveAsBinary);
	emscripten::function ("getLastError", &wasm_getLastError);
	emscripten::function ("clearError", &wasm_clearError);
}

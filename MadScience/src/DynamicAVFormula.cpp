#include "DynamicAVFormula.h"

#include "DynamicAV.h"
#include "Util/EditorIDIndex.h"
#include "Util/FormLookup.h"

#include "RE/A/Actor.h"
#include "RE/B/BGSInventoryItem.h"
#include "RE/B/BGSKeyword.h"
#include "RE/B/BGSKeywordForm.h"
#include "RE/B/BSContainer.h"
#include "RE/P/PlayerCharacter.h"
#include "RE/T/TESGlobal.h"
#include "RE/T/TESNPC.h"
#include "RE/T/TESObjectREFR.h"
#include "RE/T/TESRace.h"

#include <cctype>
#include <cmath>
#include <numbers>
#include <vector>

namespace SFCF::DynamicAV::Formula
{
	namespace
	{
		enum class Op : std::uint8_t
		{
			kNum,
			kName,  // bare word / quoted string: an AV on the subject, or an argument name
			kCall,
			kNeg,
			kNot,
			kAdd,
			kSub,
			kMul,
			kDiv,
			kMod,
			kLt,
			kLe,
			kGt,
			kGe,
			kEq,
			kNe,
			kAnd,
			kOr,
			kIf,  // ternary
		};

		struct Node
		{
			Op                 op{ Op::kNum };
			float              num{ 0.0f };
			std::string        text;  // name / function
			std::vector<Node>  kids;
		};
	}

	class Program
	{
	public:
		std::string source;
		Node        root;
	};

	namespace
	{
		// ---------------------------------------------------------------- parse

		class Parser
		{
		public:
			explicit Parser(std::string_view a_text) : _s(a_text) {}

			bool Parse(Node& a_out, std::string& a_error)
			{
				if (!Ternary(a_out)) {
					a_error = _error;
					return false;
				}
				Skip();
				if (_i != _s.size()) {
					a_error = std::format("unexpected '{}' at {}", _s[_i], _i);
					return false;
				}
				return true;
			}

		private:
			std::string_view _s;
			std::size_t      _i{ 0 };
			std::string      _error;
			int              _depth{ 0 };

			void Skip()
			{
				while (_i < _s.size() && std::isspace(static_cast<unsigned char>(_s[_i]))) {
					++_i;
				}
			}

			bool Eat(std::string_view a_tok)
			{
				Skip();
				if (_s.substr(_i).starts_with(a_tok)) {
					_i += a_tok.size();
					return true;
				}
				return false;
			}

			bool Fail(std::string a_why)
			{
				if (_error.empty()) {
					_error = std::move(a_why);
				}
				return false;
			}

			static Node Bin(Op a_op, Node a_l, Node a_r)
			{
				Node n;
				n.op = a_op;
				n.kids.push_back(std::move(a_l));
				n.kids.push_back(std::move(a_r));
				return n;
			}

			bool Ternary(Node& a_out)
			{
				if (++_depth > 64) {
					return Fail("formula nests too deep");
				}
				Node cond;
				if (!Or(cond)) {
					return false;
				}
				if (Eat("?")) {
					Node a, b;
					if (!Ternary(a)) {
						return false;
					}
					if (!Eat(":")) {
						return Fail(std::format("expected ':' at {}", _i));
					}
					if (!Ternary(b)) {
						return false;
					}
					Node n;
					n.op = Op::kIf;
					n.kids = { std::move(cond), std::move(a), std::move(b) };
					a_out = std::move(n);
				} else {
					a_out = std::move(cond);
				}
				--_depth;
				return true;
			}

			bool Or(Node& a_out)
			{
				if (!And(a_out)) {
					return false;
				}
				while (Eat("||")) {
					Node r;
					if (!And(r)) {
						return false;
					}
					a_out = Bin(Op::kOr, std::move(a_out), std::move(r));
				}
				return true;
			}

			bool And(Node& a_out)
			{
				if (!Compare(a_out)) {
					return false;
				}
				while (Eat("&&")) {
					Node r;
					if (!Compare(r)) {
						return false;
					}
					a_out = Bin(Op::kAnd, std::move(a_out), std::move(r));
				}
				return true;
			}

			bool Compare(Node& a_out)
			{
				if (!Sum(a_out)) {
					return false;
				}
				for (;;) {
					Op op;
					if (Eat("<=")) {
						op = Op::kLe;
					} else if (Eat(">=")) {
						op = Op::kGe;
					} else if (Eat("==")) {
						op = Op::kEq;
					} else if (Eat("!=")) {
						op = Op::kNe;
					} else if (Eat("<")) {
						op = Op::kLt;
					} else if (Eat(">")) {
						op = Op::kGt;
					} else {
						return true;
					}
					Node r;
					if (!Sum(r)) {
						return false;
					}
					a_out = Bin(op, std::move(a_out), std::move(r));
				}
			}

			bool Sum(Node& a_out)
			{
				if (!Product(a_out)) {
					return false;
				}
				for (;;) {
					Op op;
					if (Eat("+")) {
						op = Op::kAdd;
					} else if (Eat("-")) {
						op = Op::kSub;
					} else {
						return true;
					}
					Node r;
					if (!Product(r)) {
						return false;
					}
					a_out = Bin(op, std::move(a_out), std::move(r));
				}
			}

			bool Product(Node& a_out)
			{
				if (!Unary(a_out)) {
					return false;
				}
				for (;;) {
					Op op;
					if (Eat("*")) {
						op = Op::kMul;
					} else if (Eat("/")) {
						op = Op::kDiv;
					} else if (Eat("%")) {
						op = Op::kMod;
					} else {
						return true;
					}
					Node r;
					if (!Unary(r)) {
						return false;
					}
					a_out = Bin(op, std::move(a_out), std::move(r));
				}
			}

			bool Unary(Node& a_out)
			{
				Skip();
				// "!=" is a binary operator; "!" alone is not.
				if (_i < _s.size() && _s[_i] == '!' && !(_i + 1 < _s.size() && _s[_i + 1] == '=')) {
					++_i;
					Node n;
					n.op = Op::kNot;
					n.kids.emplace_back();
					if (!Unary(n.kids.back())) {
						return false;
					}
					a_out = std::move(n);
					return true;
				}
				if (Eat("-")) {
					Node n;
					n.op = Op::kNeg;
					n.kids.emplace_back();
					if (!Unary(n.kids.back())) {
						return false;
					}
					a_out = std::move(n);
					return true;
				}
				Eat("+");
				return Primary(a_out);
			}

			static bool IsWordChar(char c)
			{
				const auto u = static_cast<unsigned char>(c);
				// No ':' (the ternary needs it); names with odd characters go in quotes.
				return std::isalnum(u) || c == '_' || c == '.';
			}

			bool Primary(Node& a_out)
			{
				Skip();
				if (_i >= _s.size()) {
					return Fail("formula ends early");
				}
				const char c = _s[_i];
				if (c == '(') {
					++_i;
					if (!Ternary(a_out)) {
						return false;
					}
					if (!Eat(")")) {
						return Fail(std::format("expected ')' at {}", _i));
					}
					return true;
				}
				if (std::isdigit(static_cast<unsigned char>(c)) || c == '.') {
					const auto start = _i;
					while (_i < _s.size() && (std::isdigit(static_cast<unsigned char>(_s[_i])) || _s[_i] == '.')) {
						++_i;
					}
					// exponent
					if (_i < _s.size() && (_s[_i] == 'e' || _s[_i] == 'E')) {
						auto j = _i + 1;
						if (j < _s.size() && (_s[j] == '+' || _s[j] == '-')) {
							++j;
						}
						if (j < _s.size() && std::isdigit(static_cast<unsigned char>(_s[j]))) {
							_i = j;
							while (_i < _s.size() && std::isdigit(static_cast<unsigned char>(_s[_i]))) {
								++_i;
							}
						}
					}
					const std::string tok{ _s.substr(start, _i - start) };
					try {
						a_out.op = Op::kNum;
						a_out.num = std::stof(tok);
					} catch (...) {
						return Fail(std::format("bad number '{}'", tok));
					}
					return true;
				}
				if (c == '"') {
					const auto end = _s.find('"', _i + 1);
					if (end == std::string_view::npos) {
						return Fail("unclosed string");
					}
					a_out.op = Op::kName;
					a_out.text = std::string{ _s.substr(_i + 1, end - _i - 1) };
					_i = end + 1;
					return true;
				}
				if (IsWordChar(c)) {
					const auto start = _i;
					while (_i < _s.size() && IsWordChar(_s[_i])) {
						++_i;
					}
					std::string word{ _s.substr(start, _i - start) };
					if (Eat("(")) {
						Node call;
						call.op = Op::kCall;
						std::ranges::transform(word, word.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
						call.text = std::move(word);
						if (!Eat(")")) {
							do {
								call.kids.emplace_back();
								if (!Ternary(call.kids.back())) {
									return false;
								}
							} while (Eat(","));
							if (!Eat(")")) {
								return Fail(std::format("expected ')' after arguments of {}", call.text));
							}
						}
						a_out = std::move(call);
						return true;
					}
					std::string lower = word;
					std::ranges::transform(lower, lower.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
					if (lower == "pi") {
						a_out.op = Op::kNum;
						a_out.num = std::numbers::pi_v<float>;
					} else if (lower == "true" || lower == "false") {
						a_out.op = Op::kNum;
						a_out.num = lower == "true" ? 1.0f : 0.0f;
					} else {
						a_out.op = Op::kName;
						a_out.text = std::move(word);
					}
					return true;
				}
				return Fail(std::format("unexpected '{}' at {}", c, _i));
			}
		};

		// ----------------------------------------------------------------- eval

		[[nodiscard]] RE::TESObjectREFR* Player()
		{
			return RE::PlayerCharacter::GetSingleton();
		}

		[[nodiscard]] RE::TESForm* FormByName(std::string_view a_name)
		{
			if (auto* f = EditorIDIndex::Find(a_name)) {
				return f;
			}
			return Forms::ByEditorID(a_name);
		}

		[[nodiscard]] float ValueByName(RE::TESObjectREFR* a_ref, std::string_view a_name, bool a_base)
		{
			const auto h = Find(a_name);
			if (h == kNone || !a_ref) {
				return 0.0f;
			}
			return a_base ? GetBase(a_ref, h) : Get(a_ref, h);
		}

		[[nodiscard]] float ItemCount(RE::TESObjectREFR* a_ref, std::string_view a_item)
		{
			auto* item = Forms::AsBound(FormByName(a_item));
			if (!a_ref || !item) {
				return 0.0f;
			}
			std::uint64_t n = 0;
			a_ref->ForEachInventoryItem([&](const RE::BGSInventoryItem& a_entry) {
				if (a_entry.object == item) {
					for (const auto& stack : a_entry.stacks) {
						n += stack.count;
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return static_cast<float>(n);
		}

		[[nodiscard]] float Distance(RE::TESObjectREFR* a_ref, std::string_view a_target)
		{
			RE::TESObjectREFR* other = nullptr;
			std::string lower{ a_target };
			std::ranges::transform(lower, lower.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
			if (lower == "player") {
				other = Player();
			} else if (auto* f = FormByName(a_target)) {
				other = f->As<RE::TESObjectREFR>();
			}
			if (!a_ref || !other) {
				return -1.0f;
			}
			// Positions only: refs in different worlds still get a number, so
			// formulas that care should also check a list or a keyword.
			const auto a = a_ref->GetPosition();
			const auto b = other->GetPosition();
			const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
			return std::sqrt(dx * dx + dy * dy + dz * dz);
		}

		[[nodiscard]] bool SubjectHasKeyword(RE::TESObjectREFR* a_ref, std::string_view a_keyword)
		{
			auto* kw = FormByName(a_keyword);
			auto* keyword = kw ? kw->As<RE::BGSKeyword>() : nullptr;
			auto* actor = a_ref ? a_ref->As<RE::Actor>() : nullptr;
			if (!keyword || !actor) {
				return false;
			}
			// BGSKeywordForm::HasKeyword walks the arrays; no engine call.
			if (auto* npc = actor->GetNPC(); npc && static_cast<RE::BGSKeywordForm*>(npc)->HasKeyword(keyword)) {
				return true;
			}
			return actor->race && static_cast<RE::BGSKeywordForm*>(actor->race)->HasKeyword(keyword);
		}

		// The text of a name-taking argument: a bare word or a string.
		[[nodiscard]] const std::string* NameArg(const Node& a_call, std::size_t a_index)
		{
			if (a_index >= a_call.kids.size() || a_call.kids[a_index].op != Op::kName) {
				return nullptr;
			}
			return &a_call.kids[a_index].text;
		}

		float Eval(const Node& a_node, RE::TESObjectREFR* a_subject);

		float Call(const Node& a_node, RE::TESObjectREFR* a_subject)
		{
			const auto& fn = a_node.text;
			const auto  argc = a_node.kids.size();
			const auto  arg = [&](std::size_t i) { return i < argc ? Eval(a_node.kids[i], a_subject) : 0.0f; };

			// Functions that take a name, not a number.
			if (fn == "av" || fn == "base" || fn == "pav" || fn == "global" || fn == "items" || fn == "pitems" ||
				fn == "dist" || fn == "inlist" || fn == "listcount" || fn == "haskw") {
				const auto* name = NameArg(a_node, 0);
				if (!name) {
					return 0.0f;
				}
				if (fn == "av") {
					return ValueByName(a_subject, *name, false);
				}
				if (fn == "base") {
					return ValueByName(a_subject, *name, true);
				}
				if (fn == "pav") {
					return ValueByName(Player(), *name, false);
				}
				if (fn == "global") {
					auto* f = FormByName(*name);
					auto* g = f ? f->As<RE::TESGlobal>() : nullptr;
					return g ? g->GetValue() : 0.0f;
				}
				if (fn == "items") {
					return ItemCount(a_subject, *name);
				}
				if (fn == "pitems") {
					return ItemCount(Player(), *name);
				}
				if (fn == "dist") {
					return Distance(a_subject, *name);
				}
				if (fn == "inlist") {
					if (!a_subject) {
						return 0.0f;
					}
					const auto self = static_cast<std::uint32_t>(a_subject->GetFormID());
					return ListHas(*name, self) ? 1.0f : 0.0f;
				}
				if (fn == "listcount") {
					return static_cast<float>(ListCount(*name));
				}
				return SubjectHasKeyword(a_subject, *name) ? 1.0f : 0.0f;  // haskw
			}

			if (fn == "isplayer") {
				return a_subject && a_subject == Player() ? 1.0f : 0.0f;
			}
			if (fn == "if") {
				return arg(0) != 0.0f ? arg(1) : arg(2);
			}
			if (fn == "min" || fn == "max") {
				if (argc == 0) {
					return 0.0f;
				}
				float v = arg(0);
				for (std::size_t i = 1; i < argc; ++i) {
					const float w = arg(i);
					v = fn == "min" ? (std::min)(v, w) : (std::max)(v, w);
				}
				return v;
			}
			if (fn == "clamp") {
				const float lo = arg(1), hi = arg(2);
				return lo <= hi ? std::clamp(arg(0), lo, hi) : arg(0);
			}
			if (fn == "abs") {
				return std::fabs(arg(0));
			}
			if (fn == "floor") {
				return std::floor(arg(0));
			}
			if (fn == "ceil") {
				return std::ceil(arg(0));
			}
			if (fn == "round") {
				return std::round(arg(0));
			}
			if (fn == "sqrt") {
				const float v = arg(0);
				return v > 0.0f ? std::sqrt(v) : 0.0f;
			}
			if (fn == "pow") {
				const float v = std::pow(arg(0), arg(1));
				return std::isfinite(v) ? v : 0.0f;
			}

			// Native evaluator registered by a C++ module.
			std::vector<float> args;
			args.reserve(argc);
			for (std::size_t i = 0; i < argc; ++i) {
				args.push_back(arg(i));
			}
			bool found = false;
			const float v = CallEvaluator(fn, a_subject, args, found);
			return found && std::isfinite(v) ? v : 0.0f;
		}

		float Eval(const Node& a_node, RE::TESObjectREFR* a_subject)
		{
			const auto k = [&](std::size_t i) { return Eval(a_node.kids[i], a_subject); };
			switch (a_node.op) {
			case Op::kNum:
				return a_node.num;
			case Op::kName:
				return ValueByName(a_subject, a_node.text, false);
			case Op::kCall:
				return Call(a_node, a_subject);
			case Op::kNeg:
				return -k(0);
			case Op::kNot:
				return k(0) == 0.0f ? 1.0f : 0.0f;
			case Op::kAdd:
				return k(0) + k(1);
			case Op::kSub:
				return k(0) - k(1);
			case Op::kMul:
				return k(0) * k(1);
			case Op::kDiv:
				{
					const float d = k(1);
					return d != 0.0f ? k(0) / d : 0.0f;
				}
			case Op::kMod:
				{
					const float d = k(1);
					return d != 0.0f ? std::fmod(k(0), d) : 0.0f;
				}
			case Op::kLt:
				return k(0) < k(1) ? 1.0f : 0.0f;
			case Op::kLe:
				return k(0) <= k(1) ? 1.0f : 0.0f;
			case Op::kGt:
				return k(0) > k(1) ? 1.0f : 0.0f;
			case Op::kGe:
				return k(0) >= k(1) ? 1.0f : 0.0f;
			case Op::kEq:
				return k(0) == k(1) ? 1.0f : 0.0f;
			case Op::kNe:
				return k(0) != k(1) ? 1.0f : 0.0f;
			case Op::kAnd:
				return (k(0) != 0.0f && k(1) != 0.0f) ? 1.0f : 0.0f;
			case Op::kOr:
				return (k(0) != 0.0f || k(1) != 0.0f) ? 1.0f : 0.0f;
			case Op::kIf:
				return k(0) != 0.0f ? k(1) : k(2);
			}
			return 0.0f;
		}
	}

	std::shared_ptr<const Program> Compile(std::string_view a_text, std::string& a_error)
	{
		auto program = std::make_shared<Program>();
		program->source = std::string{ a_text };
		Parser parser{ program->source };
		if (!parser.Parse(program->root, a_error)) {
			return nullptr;
		}
		return program;
	}

	float Run(const Program& a_program, RE::TESObjectREFR* a_subject)
	{
		const float v = Eval(a_program.root, a_subject);
		return std::isfinite(v) ? v : 0.0f;
	}

	const std::string& Source(const Program& a_program)
	{
		return a_program.source;
	}
}

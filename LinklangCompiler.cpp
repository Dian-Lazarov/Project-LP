#include <iostream>
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <fstream>
#include <sstream>
#include <cstdint>
#include <iomanip>

using namespace std;

// Изброен тип за класовете памет
enum class SymbolClass {
	PRIVATE_CLASS,
	SHARED,
	SEM,
	CONST_CLASS,
	STRING_CONST,
	TEMP,
	UNDEFINED      // default
};

// Структура на записа в символната таблица
struct SymbolRecord {
	string symbol;
	int code;
	SymbolClass cls;
	int val;
	int addr;
	// Полета за следене на неизползвани променливи
	bool isUsed = false;
	int declLine = 0;
	int declCol = 0;
};

// Структура за тетрада (quadruple)
struct Quadruple {
	string op;    // Операция (+, -, *, /, =, xout, JMP и т.н.)
	int arg1;     // Индекс в символната таблица на операнд 1 (-1, ако липсва)
	int arg2;     // Индекс в символната таблица на операнд 2 (-1, ако липсва)
	int result;   // Индекс в символната таблица за резултат (-1, ако липсва)
};

// ========================
// Символна таблица
// ========================
class SymbolTable {
private:

	// Векторът съхранява самите записи и осигурява целочислена позиция (индекс)
	vector<SymbolRecord> records;

	// Хеш-таблицата съпоставя лексемата (symbol) към нейната позиция във вектора
	unordered_map<string, int> hashTable;

public:

	// Основна функция: търси символ, добавя го при липса и връща позицията му
	int getOrInsert(const string& symbol, int code = 0, SymbolClass cls = SymbolClass::UNDEFINED, int val = 0, int addr = 0) {

		// 1. Търсене на символа в хеш-таблицата
		auto it = hashTable.find(symbol);
		if (it != hashTable.end()) {
			return it->second; // Връща позицията на вече съществуващия символ
		}

		// 2. Добавяне на нов символ, ако не е намерен
		int position = records.size();
		SymbolRecord newRecord = { symbol, code, cls, val, addr };

		records.push_back(newRecord);
		hashTable[symbol] = position; // Запис в хеш-таблицата с текущата позиция

		// 3. Връщане на позицията на новодобавения символ
		return position;
	}

	// Помощна функция за извличане на запис по неговата позиция (за нуждите на семантичния анализатор и генератора на байткод)
	SymbolRecord& getRecord(int position) {
		if (position < 0 || position >= records.size()) {
			throw out_of_range("Невалидна позиция в символната таблица.");
		}
		return records[position];
	}

	// Функция за разпределяне на адресите в паметта
	int allocateAddresses() {
		int addressCounter = 0; // Брояч за частния блок
		for (auto& rec : records) {
			// Отделяме памет само за променливи, които съществуват по време на изпълнение
			if (rec.cls == SymbolClass::PRIVATE_CLASS || rec.cls == SymbolClass::SHARED ||
				rec.cls == SymbolClass::SEM || rec.cls == SymbolClass::TEMP) {
				rec.addr = addressCounter++;
			}
		}
		// Връща общия размер на данните (data_size)
		return addressCounter;
	}

	// Помощна функция за обновяване на адрес на символ след фазата на семантичен анализ
	void updateAddress(int position, int newAddr) {
		if (position >= 0 && position < records.size()) {
			records[position].addr = newAddr;
		}
	}

	static string classToString(SymbolClass cls) {
		switch (cls) {
		case SymbolClass::PRIVATE_CLASS: return "PRIVATE";
		case SymbolClass::SHARED:        return "SHARED";
		case SymbolClass::SEM:           return "SEM";
		case SymbolClass::CONST_CLASS:   return "CONST";
		case SymbolClass::STRING_CONST:  return "STRING";
		case SymbolClass::TEMP:          return "TEMP";
		default:                         return "UNDEF";
		}
	}

	// Помощна функция за принтиране на символната таблица
	void printTable() {
		const size_t MIN_SYM_LEN = 12;
		const size_t MAX_SYM_LEN = 36;

		// Изчисляваме точната ширина на колоната „Символ“ спрямо най-дългия запис
		vector<string> displaySymbols;
		displaySymbols.reserve(records.size());
		size_t maxLen = MIN_SYM_LEN;

		for (const auto& rec : records) {
			string disp = formatSymbol(rec.symbol, MAX_SYM_LEN);
			if (disp.size() > maxLen) {
				maxLen = disp.size();
			}
			displaySymbols.push_back(disp);
		}

		const int symColWidth = (int)(maxLen + 3); // Гарантира поне 3 интервала преди „Клас“
		const int totalWidth = 6 + symColWidth + 10 + 10 + 8;

		cout << "\n=== Символна таблица ===" << endl;
		cout << left
			<< setw(6) << "Поз."
			<< setw(symColWidth) << "Символ"
			<< setw(10) << "Клас"
			<< setw(10) << "Стойност"
			<< setw(8) << "Адрес" << endl;
		cout << string(totalWidth, '-') << endl;

		for (size_t i = 0; i < records.size(); ++i) {
			const auto& rec = records[i];
			string addrStr;
			if (rec.cls == SymbolClass::SHARED || rec.cls == SymbolClass::SEM) {
				addrStr = "ext[" + to_string(rec.addr) + "]";
			}
			else if (rec.addr >= 0) {
				addrStr = to_string(rec.addr);
			}
			else {
				addrStr = "-";
			}

			cout << left
				<< setw(6) << i
				<< setw(symColWidth) << displaySymbols[i]
				<< setw(10) << classToString(rec.cls)
				<< setw(10) << rec.val
				<< setw(8) << addrStr << endl;
		}
		cout << string(totalWidth, '-') << endl;
	}

	// Функция за извеждане на предупреждения (W01)
	void printUnusedWarnings() {
		for (const auto& rec : records) {
			if ((rec.cls == SymbolClass::PRIVATE_CLASS || rec.cls == SymbolClass::SHARED || rec.cls == SymbolClass::SEM) && !rec.isUsed) {
				cout << "Предупреждение (Ред " << rec.declLine << ", Колона " << rec.declCol
					<< "): Декларирана, но неизползвана променлива '" << rec.symbol << "'" << endl;
			}
		}
	}

	// Метод за достъп до вектора със записи
	vector<SymbolRecord>& getRecords() {
		return records;
	}

	// Преобразува UTF-8 кирилица към Windows-1251 само за коректно отпечатване в конзолата
	static string utf8ToWin1251(const string& s) {
		string out;
		out.reserve(s.size());

		for (size_t i = 0; i < s.size(); ++i) {
			unsigned char c1 = (unsigned char)s[i];

			if (c1 == 0xD0 && i + 1 < s.size()) {
				unsigned char c2 = (unsigned char)s[i + 1];
				if (c2 >= 0x90 && c2 <= 0xBF) {      // А–Я, а–п
					out.push_back((char)(c2 + 0x30));
					++i;
					continue;
				}
				if (c2 == 0x81) {                    // Ё
					out.push_back((char)0xA8);
					++i;
					continue;
				}
			}
			else if (c1 == 0xD1 && i + 1 < s.size()) {
				unsigned char c2 = (unsigned char)s[i + 1];
				if (c2 >= 0x80 && c2 <= 0x8F) {      // р–я
					out.push_back((char)(c2 + 0x70));
					++i;
					continue;
				}
				if (c2 == 0x91) {                    // ё
					out.push_back((char)0xB8);
					++i;
					continue;
				}
			}
			else if (c1 == 0xE2 && i + 2 < s.size() &&
				(unsigned char)s[i + 1] == 0x84 &&
				(unsigned char)s[i + 2] == 0x96) { // №
				out.push_back((char)0xB9);
				i += 2;
				continue;
			}

			out.push_back((char)c1);
		}
		return out;
	}

	// Форматира символа за таблицата: кирилица + екраниране + съкращаване при много дълги низове
	static string formatSymbol(const string& raw, size_t maxLen) {
		string s = utf8ToWin1251(raw);
		string clean;
		clean.reserve(s.size());

		for (char ch : s) {
			if (ch == '\n')      clean += "\\n";
			else if (ch == '\r') clean += "\\r";
			else if (ch == '\t') clean += "\\t";
			else                 clean.push_back(ch);
		}

		if (clean.size() > maxLen) {
			return clean.substr(0, maxLen - 3) + "...";
		}
		return clean;
	}
};

// =====================================
// Лексикален анализатор (Lexer)
// =====================================
enum class TokenType {
	KEYWORD,
	IDENTIFIER,
	NUMBER,
	STRING_LITERAL,
	OPERATOR,
	DELIMITER,
	COMMENT,
	END_OF_FILE,
	ERROR_TOKEN
};

// Структура, описваща един разпознат токен
struct Token {
	TokenType type;
	string lexeme;
	int line;
	int col;
	int symTablePos; // Позиция в символната таблица (-1 ако не е приложимо)
};

class Lexer {
private:
	string source;
	int pos;
	int line;
	int col;
	SymbolTable& symTable;

	unordered_set<string> keywords = {
		"core", "int", "shared", "sem", "if", "else",
		"while", "for", "and", "or", "not", "xin",
		"xout", "init", "wait", "signal"
	};

	char peek(int offset = 0) {
		if (pos + offset >= source.length()) return '\0';
		return source[pos + offset];
	}

	char advance() {
		if (pos >= source.length()) return '\0';
		char current = source[pos++];
		if (current == '\n') {
			line++;
			col = 1;
		}
		else {
			col++;
		}
		return current;
	}

public:
	// Конструктор: зарежда файла и прави обръщение към символната таблица
	Lexer(const string& filename, SymbolTable& table) : pos(0), line(1), col(1), symTable(table) {
		ifstream file(filename);
		if (!file.is_open()) {
			// Хвърляме изключение при невъзможност за отваряне
			throw runtime_error("Файлът " + filename + " не може да бъде отворен!");
		}
		stringstream buffer;
		buffer << file.rdbuf();
		source = buffer.str();

		// Премахване на скрития маркер (UTF-8-BOM), ако съществува в началото
		if (source.size() >= 3 &&
			(unsigned char)source[0] == 0xEF &&
			(unsigned char)source[1] == 0xBB &&
			(unsigned char)source[2] == 0xBF) {
			source.erase(0, 3);
		}
	}

	Token getNextToken() {
		while (pos < source.length()) {
			char c = peek();

			// Прескачане на интервали, табулации и празни редове
			if (isspace((unsigned char)c)) {
				advance();
				continue;
			}

			int startCol = col;
			int startLine = line;

			// Състояния S1: Идентификатори и ключови/служебни думи
			if (isalpha((unsigned char)c)) {
				string word = "";
				while (isalnum((unsigned char)peek()) || peek() == '_') {
					word += advance();
				}

				// Проверка дали е ключова дума
				if (keywords.find(word) != keywords.end()) {
					return { TokenType::KEYWORD, word, startLine, startCol, -1 };
				}

				// Ако е идентификатор, добавяме го в символната таблица
				int symPos = symTable.getOrInsert(word, 100, SymbolClass::UNDEFINED, 0, 0);
				return { TokenType::IDENTIFIER, word, startLine, startCol, symPos };
			}

			// Състояния S2: Числови константи
			if (isdigit((unsigned char)c)) {
				string numStr = "";
				while (isdigit(peek())) {
					numStr += advance();
				}
				// Добавяме числото в символната таблица като константа
				int val = stoi(numStr);
				int symPos = symTable.getOrInsert(numStr, 101, SymbolClass::CONST_CLASS, val, 0);
				return { TokenType::NUMBER, numStr, startLine, startCol, symPos };
			}

			// Състояния S3: Текстови константи
			if (c == '#') {
				string strLit = "";
				strLit += advance(); // Консумираме началното #
				while (peek() != '#' && peek() != '\n' && peek() != '\0') {
					strLit += advance();
				}
				if (peek() == '#') {
					strLit += advance(); // Консумираме крайното #
					return { TokenType::STRING_LITERAL, strLit, startLine, startCol, -1 };
				}
				else {
					// Ако стигнем нов ред или край на файл без затварящ диез (#)
					throw runtime_error("Лексикална грешка (Ред " + to_string(startLine) + ", Колона " + to_string(startCol) + "): Незатворена текстова константа");
				}
			}

			// Състояния S4-S5: Едноредови коментари (~~)
			if (c == '~' && peek(1) == '~') {
				string comment = "";
				comment += advance(); // ~
				comment += advance(); // ~
				while (peek() != '\n' && peek() != '\0') {
					comment += advance();
				}
				return { TokenType::COMMENT, comment, startLine, startCol, -1 };
			}

			// Състояния S6-S8: Многоредови коментари (/~ ... ~/)
			if (c == '/' && peek(1) == '~') {
				string comment = "";
				comment += advance(); // /
				comment += advance(); // ~
				while (peek() != '\0') {
					if (peek() == '~' && peek(1) == '/') {
						comment += advance(); // ~
						comment += advance(); // /
						break;
					}
					comment += advance();
				}
				return { TokenType::COMMENT, comment, startLine, startCol, -1 };
			}

			// Разделители
			if (c == '{' || c == '}' || c == '(' || c == ')' || c == ';' || c == ',') {
				string delim(1, advance());
				return { TokenType::DELIMITER, delim, startLine, startCol, -1 };
			}

			// Оператор за присвоянане и аритметични оператори
			if (c == '=' || c == '+' || c == '-' || c == '*' || c == '/') {
				string op(1, advance());
				return { TokenType::OPERATOR, op, startLine, startCol, -1 };
			}

			// Оператори за сравнение (<, <=, >, >=)
			if (c == '<' || c == '>') {
				string op = "";
				op += advance(); // Консумираме '<' или '>'

				// Проверяваме дали следващият символ е '='
				if (peek() == '=') {
					op += advance(); // Консумираме '=' и операторът става '<=' или '>='
				}
				return { TokenType::OPERATOR, op, startLine, startCol, -1 };
			}

			// Оператори за равенство/еквивалентност и различие (?=, @=)
			if (c == '?' || c == '@') {
				string op = "";
				op += advance(); // Консумираме '?' или '@'

				// Проверяваме дали следващият символ е '='
				if (peek() == '=') {
					op += advance(); // Консумираме '=' и операторът става '?=' или '@='
					return { TokenType::OPERATOR, op, startLine, startCol, -1 };
				}
				else {
					// Тъй като '?' и '@' не са самостоятелни оператори, липсата на '=' след тях е лексикална грешка.
					throw runtime_error("Лексикална грешка (Ред " + to_string(startLine) + ", Колона " + to_string(startCol) + "): Непознат символ '" + op + "'");
				}
			}

			// Непознат символ
			string err(1, advance());
			throw runtime_error("Лексикална грешка (Ред " + to_string(startLine) + ", Колона " + to_string(startCol) + "): Непознат символ '" + err + "'");
		}

		return { TokenType::END_OF_FILE, "EOF", line, col, -1 };
	}
};

// =======================================
// Синтактичен анализатор (Parser)
// =======================================
class Parser {
private:
	Lexer& lexer;
	SymbolTable& symTable; // Обръщение към символната таблица
	Token currentToken;
	bool hasError = false; // Флаг за отчитане на грешки

	// Брояч за временните променливи (TEMP)
	int tempCount = 1;

	// Списък с генерирания междинен код
	vector<Quadruple> quads;

	// Метод за генериране на нова тетрада
	int emit(const string& op, int arg1, int arg2, int result) {
		quads.push_back({ op, arg1, arg2, result });
		return quads.size() - 1; // Връща номера на инструкцията
	}

	// Обратно кърпене (backpatching) на целевия адрес при преход (BRZ / JMP)
	void patch(int quadIndex, int targetAddress) {
		if (quadIndex >= 0 && quadIndex < (int)quads.size()) {
			quads[quadIndex].arg1 = targetAddress;
		}
	}

	// Извлича следващия токен, като автоматично прескача коментарите
	void nextToken() {
		do {
			currentToken = lexer.getNextToken();
		} while (currentToken.type == TokenType::COMMENT);
	}

	// Проверява дали текущият токен съвпада с очаквания. Ако да - продължава напред
	void match(TokenType expectedType, const string& expectedLexeme = "") {
		if (currentToken.type == expectedType &&
			(expectedLexeme == "" || currentToken.lexeme == expectedLexeme)) {
			nextToken();
		}
		else {
			string expected = expectedLexeme != "" ? expectedLexeme : "тип " + to_string((int)expectedType);
			throw runtime_error("Синтактична грешка (Ред " + to_string(currentToken.line) +
				", Колона " + to_string(currentToken.col) +
				"): Очаква се '" + expected + "', но е намерено '" + currentToken.lexeme + "'");
		}
	}

	// Метод за възстановяване от синтактична грешка
	void synchronize() {
		hasError = true;

		nextToken(); // Прескачаме проблемния токен

		while (currentToken.type != TokenType::END_OF_FILE) {
			// Ако сме стигнали край на оператор
			if (currentToken.lexeme == ";") {
				nextToken();
				return;
			}

			// Ако сме стигнали началото на нова декларация или оператор
			if (currentToken.type == TokenType::KEYWORD) {
				if (currentToken.lexeme == "int" || currentToken.lexeme == "shared" ||
					currentToken.lexeme == "sem" || currentToken.lexeme == "if" ||
					currentToken.lexeme == "while" || currentToken.lexeme == "for" ||
					currentToken.lexeme == "xin" || currentToken.lexeme == "xout" ||
					currentToken.lexeme == "init" || currentToken.lexeme == "wait" ||
					currentToken.lexeme == "signal") {
					return;
				}
			}
			nextToken();
		}
	}

	// ==================================
	// Семантичен анализ (методи)
	// ==================================

	void semanticError(const Token& t, const string& msg) {
		cerr << "Семантична грешка (Ред " << t.line << ", Колона " << t.col << "): " << msg << endl;
		hasError = true;
	}

	// Деклариране на нов символ (проверява за M02)
	void declareSymbol(const Token& t, SymbolClass cls) {
		SymbolRecord& rec = symTable.getRecord(t.symTablePos);
		if (rec.cls != SymbolClass::UNDEFINED) {
			semanticError(t, "Повторна декларация на името '" + t.lexeme + "'");
		}
		else {
			rec.cls = cls; // Задаваме съответния клас памет (PRIVATE, SHARED, SEM)
			// Запазваме позицията на декларацията
			rec.declLine = t.line;
			rec.declCol = t.col;
		}
	}

	// Проверка при използване на променлива (проверява за M01 и M03)
	void checkVarUsage(const Token& t) {
		SymbolRecord& rec = symTable.getRecord(t.symTablePos);
		rec.isUsed = true; // Маркираме променливата като използвана

		if (rec.cls == SymbolClass::UNDEFINED) {
			semanticError(t, "Използване на недекларирана променлива '" + t.lexeme + "'");
			rec.cls = SymbolClass::PRIVATE_CLASS; // Потискане на повтарящи се грешки
		}
		else if (rec.cls == SymbolClass::SEM) {
			semanticError(t, "Семафорът '" + t.lexeme + "' не може да се използва като променлива");
		}
	}

	// Проверка при използване на семафор в init/wait/signal (проверява за M01 и M04)
	void checkSemUsage(const Token& t) {
		SymbolRecord& rec = symTable.getRecord(t.symTablePos);
		rec.isUsed = true; // Маркираме семафора като използван

		if (rec.cls == SymbolClass::UNDEFINED) {
			semanticError(t, "Използване на недекларирана променлива '" + t.lexeme + "'");
			rec.cls = SymbolClass::SEM;
		}
		else if (rec.cls != SymbolClass::SEM) {
			semanticError(t, "Аргументът '" + t.lexeme + "' в синхронизиращ примитив не е семафор");
		}
	}

	// Създаване на временна променлива (TEMP) за междинни изчисления
	int createTemp() {
		string tempName = "&" + to_string(tempCount++);
		return symTable.getOrInsert(tempName, 0, SymbolClass::TEMP, 0, 0);
	}

public:
	// Метод за достъп до тетрадите
	const vector<Quadruple>& getQuads() const {
		return quads;
	}

	Parser(Lexer& lex, SymbolTable& st) : lexer(lex), symTable(st) {
		nextToken();
	}

	bool hadError() const {
		return hasError;
	}

	// program -> "core" "{" decl_part stm_list "}" ";"
	void parseProgram() {
		try {
			match(TokenType::KEYWORD, "core");
			match(TokenType::DELIMITER, "{");

			parseDeclPart();
			parseStmList();

			match(TokenType::DELIMITER, "}");
			match(TokenType::DELIMITER, ";");

			if (currentToken.type != TokenType::END_OF_FILE) {
				throw runtime_error("Синтактична грешка (Ред " + to_string(currentToken.line) +
					"): Излишни символи след края на програмата.");
			}

			if (!hasError) {
				int data_size = symTable.allocateAddresses(); // Разпределя адресите

				// Отпечатване на междинния код (тетради)
				/*cout << "\n=== Междинен код (тетради) ===" << endl;
				for (size_t i = 0; i < quads.size(); ++i) {
					string a1;
					if (quads[i].op == "BRZ" || quads[i].op == "JMP") {
						a1 = (quads[i].arg1 != -1) ? to_string(quads[i].arg1) : "?";
					}
					else {
						a1 = (quads[i].arg1 != -1) ? SymbolTable::utf8ToWin1251(symTable.getRecord(quads[i].arg1).symbol) : "-";
					}

					string a2 = (quads[i].arg2 != -1) ? SymbolTable::utf8ToWin1251(symTable.getRecord(quads[i].arg2).symbol) : "-";
					string res = (quads[i].result != -1) ? SymbolTable::utf8ToWin1251(symTable.getRecord(quads[i].result).symbol) : "-";

					cout << i << ": (" << quads[i].op << ", " << a1 << ", " << a2 << ", " << res << ")" << endl;
				}*/
			}
		}
		catch (const runtime_error& e) {
			cerr << e.what() << endl;
			hasError = true;
		}
		// Отпечатване на предупрежденията за неизползвани променливи
		symTable.printUnusedWarnings();
	}

private:
	// decl_part -> { decl }
	void parseDeclPart() {
		while (currentToken.type == TokenType::KEYWORD &&
			(currentToken.lexeme == "int" || currentToken.lexeme == "shared" || currentToken.lexeme == "sem")) {
			try {
				parseDecl();
			}
			catch (const runtime_error& e) {
				cerr << e.what() << endl;
				synchronize();
			}
		}
	}

	// decl -> "int" idlist ";" | "shared" idlist ";" | "sem" idlist ";"
	void parseDecl() {
		SymbolClass currentClass = SymbolClass::UNDEFINED;
		if (currentToken.lexeme == "int") {
			currentClass = SymbolClass::PRIVATE_CLASS;
			match(TokenType::KEYWORD, "int");
		}
		else if (currentToken.lexeme == "shared") {
			currentClass = SymbolClass::SHARED;
			match(TokenType::KEYWORD, "shared");
		}
		else if (currentToken.lexeme == "sem") {
			currentClass = SymbolClass::SEM;
			match(TokenType::KEYWORD, "sem");
		}

		parseIdList(currentClass); // Предаваме класа памет надолу
		match(TokenType::DELIMITER, ";");
	}

	// idlist -> Ident { "," Ident }
	void parseIdList(SymbolClass currentClass) {
		Token idToken = currentToken;
		match(TokenType::IDENTIFIER);
		declareSymbol(idToken, currentClass); // Семантика: Декларираме символа

		while (currentToken.type == TokenType::DELIMITER && currentToken.lexeme == ",") {
			match(TokenType::DELIMITER, ",");
			idToken = currentToken;
			match(TokenType::IDENTIFIER);
			declareSymbol(idToken, currentClass); // Семантика: Декларираме следващия
		}
	}

	// stm_list -> { stm }
	void parseStmList() {
		while (currentToken.type == TokenType::IDENTIFIER ||
			(currentToken.type == TokenType::KEYWORD &&
				(currentToken.lexeme == "if" || currentToken.lexeme == "while" ||
					currentToken.lexeme == "for" || currentToken.lexeme == "xin" ||
					currentToken.lexeme == "xout" || currentToken.lexeme == "init" ||
					currentToken.lexeme == "wait" || currentToken.lexeme == "signal"))) {
			try {
				parseStm();
			}
			catch (const runtime_error& e) {
				cerr << e.what() << endl;
				synchronize();
			}
		}
	}

	// stm -> assign_stm ";" | if_stm | while_stm | for_stm | io_stm | sync_stm ";"
	void parseStm() {
		if (currentToken.type == TokenType::IDENTIFIER) {
			parseAssignStm();
			match(TokenType::DELIMITER, ";");
		}
		else if (currentToken.lexeme == "if") {
			parseIfStm();
		}
		else if (currentToken.lexeme == "while") {
			parseWhileStm();
		}
		else if (currentToken.lexeme == "for") {
			parseForStm();
		}
		else if (currentToken.lexeme == "xin" || currentToken.lexeme == "xout") {
			parseIoStm();
			match(TokenType::DELIMITER, ";");
		}
		else if (currentToken.lexeme == "init" || currentToken.lexeme == "wait" || currentToken.lexeme == "signal") {
			parseSyncStm();
			match(TokenType::DELIMITER, ";");
		}
	}

	// assign_stm -> Ident "=" expr
	void parseAssignStm() {
		Token idToken = currentToken;
		match(TokenType::IDENTIFIER);
		checkVarUsage(idToken);

		match(TokenType::OPERATOR, "=");

		int exprRes = parseExpr(); // Изчисляваме дясната част
		emit("=", exprRes, -1, idToken.symTablePos); // Генерираме инструкция за запис
	}

	// if_stm -> "if" "(" expr ")" "{" stm_list "}" [ "else" "{" stm_list "}" ]
	void parseIfStm() {
		match(TokenType::KEYWORD, "if");
		match(TokenType::DELIMITER, "(");
		int condRes = parseExpr();
		match(TokenType::DELIMITER, ")");

		// Ако условието е 0 (лъжа), прескачаме then-блока (адресът още не е известен)
		int brzIndex = emit("BRZ", -1, condRes, -1);

		match(TokenType::DELIMITER, "{");
		parseStmList();
		match(TokenType::DELIMITER, "}");

		if (currentToken.type == TokenType::KEYWORD && currentToken.lexeme == "else") {
			// В края на then-блока добавяме безусловен преход, който да прескочи else-блока
			int jmpOverElse = emit("JMP", -1, -1, -1);

			// Кърпим BRZ да скача точно в началото на else-блока
			patch(brzIndex, (int)quads.size());

			match(TokenType::KEYWORD, "else");
			match(TokenType::DELIMITER, "{");
			parseStmList();
			match(TokenType::DELIMITER, "}");

			// Кърпим JMP да скача след края на else-блока
			patch(jmpOverElse, (int)quads.size());
		}
		else {
			// Няма else: кърпим BRZ да скача директно след then-блока
			patch(brzIndex, (int)quads.size());
		}
	}

	// while_stm -> "while" "(" expr ")" "{" stm_list "}"
	void parseWhileStm() {
		match(TokenType::KEYWORD, "while");
		match(TokenType::DELIMITER, "(");

		// Запомняме началото на проверката на условието
		int loopStart = (int)quads.size();
		int condRes = parseExpr();
		match(TokenType::DELIMITER, ")");

		// Ако условието е 0, излизаме след края на цикъла
		int brzIndex = emit("BRZ", -1, condRes, -1);

		match(TokenType::DELIMITER, "{");
		parseStmList();
		match(TokenType::DELIMITER, "}");

		// Връщане в началото на условието
		emit("JMP", loopStart, -1, -1);

		// Кърпим BRZ да сочи към първата инструкция след цикъла
		patch(brzIndex, (int)quads.size());
	}

	// for_stm -> "for" "(" assign_stm ";" expr ";" assign_stm ")" "{" stm_list "}"
	void parseForStm() {
		match(TokenType::KEYWORD, "for");
		match(TokenType::DELIMITER, "(");

		// 1. Инициализация (изпълнява се веднъж преди цикъла)
		parseAssignStm();
		match(TokenType::DELIMITER, ";");

		// 2. Условие
		int condStart = (int)quads.size();
		int condRes = parseExpr();
		match(TokenType::DELIMITER, ";");

		// При лъжа излизаме след цикъла; при истина прескачаме стъпката към тялото
		int brzExit = emit("BRZ", -1, condRes, -1);
		int jmpToBody = emit("JMP", -1, -1, -1);

		// 3. Стъпка (изпълнява се след всяко преминаване на тялото)
		int stepStart = (int)quads.size();
		parseAssignStm();
		match(TokenType::DELIMITER, ")");
		emit("JMP", condStart, -1, -1); // След стъпката се връщаме към условието

		// 4. Тяло на цикъла
		int bodyStart = (int)quads.size();
		patch(jmpToBody, bodyStart); // Кърпим прехода от условието към началото на тялото

		match(TokenType::DELIMITER, "{");
		parseStmList();
		match(TokenType::DELIMITER, "}");

		// След тялото правим безусловен преход към стъпката
		emit("JMP", stepStart, -1, -1);

		// Кърпим условния преход да сочи след края на цикъла
		patch(brzExit, (int)quads.size());
	}

	// io_stm -> "xin" "(" Ident ")" | "xout" "(" expr ")" | "xout" "(" String ")"
	void parseIoStm() {
		if (currentToken.lexeme == "xin") {
			match(TokenType::KEYWORD, "xin");
			match(TokenType::DELIMITER, "(");
			Token idToken = currentToken;
			match(TokenType::IDENTIFIER);
			checkVarUsage(idToken);

			emit("xin", idToken.symTablePos, -1, -1); // Тетрада за вход

			match(TokenType::DELIMITER, ")");
		}
		else if (currentToken.lexeme == "xout") {
			match(TokenType::KEYWORD, "xout");
			match(TokenType::DELIMITER, "(");
			if (currentToken.type == TokenType::STRING_LITERAL) {
				Token strToken = currentToken;
				match(TokenType::STRING_LITERAL);

				// Добавяме текста като STRING_CONST, за да имаме адрес в таблицата
				int strId = symTable.getOrInsert(strToken.lexeme, 0, SymbolClass::STRING_CONST, 0, 0);
				emit("xout", strId, -1, -1);
			}
			else {
				int exprRes = parseExpr();
				emit("xout", exprRes, -1, -1); // Тетрада за изход на променлива
			}
			match(TokenType::DELIMITER, ")");
		}
	}

	// Генериране на междинен код за изразите
	int parseExpr() {
		int left = parseAndExpr();
		while (currentToken.lexeme == "or") {
			match(TokenType::KEYWORD, "or");
			int right = parseAndExpr();
			int temp = createTemp();
			emit("or", left, right, temp);
			left = temp;
		}
		return left;
	}

	int parseAndExpr() {
		int left = parseRelExpr();
		while (currentToken.lexeme == "and") {
			match(TokenType::KEYWORD, "and");
			int right = parseRelExpr();
			int temp = createTemp();
			emit("and", left, right, temp);
			left = temp;
		}
		return left;
	}

	int parseRelExpr() {
		int left = parseAddExpr();
		if (currentToken.type == TokenType::OPERATOR &&
			(currentToken.lexeme == "<" || currentToken.lexeme == "<=" ||
				currentToken.lexeme == ">" || currentToken.lexeme == ">=" ||
				currentToken.lexeme == "?=" || currentToken.lexeme == "@=")) {
			string op = currentToken.lexeme;
			match(TokenType::OPERATOR);
			int right = parseAddExpr();
			int temp = createTemp();
			emit(op, left, right, temp);
			left = temp;
		}
		return left;
	}

	int parseAddExpr() {
		int left = parseTerm();
		while (currentToken.lexeme == "+" || currentToken.lexeme == "-") {
			string op = currentToken.lexeme;
			match(TokenType::OPERATOR);
			int right = parseTerm();
			int temp = createTemp();
			emit(op, left, right, temp);
			left = temp;
		}
		return left;
	}

	int parseTerm() {
		int left = parseFactor();
		while (currentToken.lexeme == "*" || currentToken.lexeme == "/") {
			string op = currentToken.lexeme;
			match(TokenType::OPERATOR);
			int right = parseFactor();
			int temp = createTemp();
			emit(op, left, right, temp);
			left = temp;
		}
		return left;
	}

	int parseFactor() {
		if (currentToken.type == TokenType::IDENTIFIER) {
			Token idToken = currentToken;
			match(TokenType::IDENTIFIER);
			checkVarUsage(idToken);
			return idToken.symTablePos; // Връщаме индекса на променливата
		}
		else if (currentToken.type == TokenType::NUMBER) {
			Token numToken = currentToken;
			match(TokenType::NUMBER);
			return numToken.symTablePos; // Връщаме индекса на константата
		}
		else if (currentToken.lexeme == "(") {
			match(TokenType::DELIMITER, "(");
			int res = parseExpr();
			match(TokenType::DELIMITER, ")");
			return res;
		}
		else if (currentToken.lexeme == "not") {
			match(TokenType::KEYWORD, "not");
			int right = parseFactor();
			int temp = createTemp();
			emit("not", right, -1, temp);
			return temp;
		}
		else if (currentToken.lexeme == "-") {
			match(TokenType::OPERATOR, "-");
			int right = parseFactor();
			int temp = createTemp();
			emit("uminus", right, -1, temp);
			return temp;
		}
		else {
			throw runtime_error("Синтактична грешка (Ред " + to_string(currentToken.line) +
				", Колона " + to_string(currentToken.col) + "): Невалиден израз.");
		}
		return -1;
	}

	void parseSyncStm() {
		if (currentToken.lexeme == "init") {
			match(TokenType::KEYWORD, "init");
			match(TokenType::DELIMITER, "(");
			Token idToken = currentToken;
			match(TokenType::IDENTIFIER);
			checkSemUsage(idToken);
			match(TokenType::DELIMITER, ",");
			int initVal = parseExpr();
			match(TokenType::DELIMITER, ")");
			emit("init", initVal, -1, idToken.symTablePos);
		}
		else if (currentToken.lexeme == "wait") {
			match(TokenType::KEYWORD, "wait");
			match(TokenType::DELIMITER, "(");
			Token idToken = currentToken;
			match(TokenType::IDENTIFIER);
			checkSemUsage(idToken);
			match(TokenType::DELIMITER, ")");
			emit("wait", idToken.symTablePos, -1, -1);
		}
		else if (currentToken.lexeme == "signal") {
			match(TokenType::KEYWORD, "signal");
			match(TokenType::DELIMITER, "(");
			Token idToken = currentToken;
			match(TokenType::IDENTIFIER);
			checkSemUsage(idToken);
			match(TokenType::DELIMITER, ")");
			emit("signal", idToken.symTablePos, -1, -1);
		}
	}
};

// =============================
// Система от инструкции
// =============================
enum Opcode : int32_t {
	OP_HALT = 0x00,
	OP_LDA = 0x11,
	OP_STA = 0x12,
	OP_LDS = 0x13,
	OP_STS = 0x14,
	OP_ADD = 0x20,
	OP_SUB = 0x21,
	OP_MUL = 0x22,
	OP_DIV = 0x23,
	OP_MOD = 0x24,
	OP_NEG = 0x25,
	OP_EQ = 0x30,
	OP_NE = 0x31,
	OP_LT = 0x32,
	OP_LE = 0x33,
	OP_GT = 0x34,
	OP_GE = 0x35,
	OP_AND = 0x36,
	OP_OR = 0x37,
	OP_NOT = 0x38,
	OP_JMP = 0x40,
	OP_JZ = 0x41,
	OP_JNZ = 0x42,
	OP_IN = 0x50,
	OP_OUT = 0x51,
	OP_OUTC = 0x52,
	OP_SEMINIT = 0x60,
	OP_WAIT = 0x62,
	OP_SIGNAL = 0x63
};

// Входна точка за външните имена
struct ExternEntry {
	int32_t cls;   // 1 = shared (общи променливи), 2 = sem (семафори)
	string name;
};


// =======================================================================
// Генератор на байткод във формата на изпълнимия модул (.vmx)
// =======================================================================
class CodeGenerator {
private:
	SymbolTable& symTable;
	const vector<Quadruple>& quads;

	vector<int32_t> dataWords;
	vector<int32_t> codeWords;
	vector<ExternEntry> externs;

	int32_t entry = 0;
	int32_t imageSize = 0;
	int32_t scratchAddr = -1;
	int32_t newlineAddr = -1;

	void emit0(int32_t op) {
		codeWords.push_back(op);
	}

	int emit1(int32_t op, int32_t operand) {
		codeWords.push_back(op);
		int operandPos = (int)codeWords.size();
		codeWords.push_back(operand);
		return operandPos; // Позиция в codeWords за backpatching
	}

	void loadToAcc(int symIdx) {
		SymbolRecord& rec = symTable.getRecord(symIdx);
		if (rec.cls == SymbolClass::SHARED) {
			emit1(OP_LDS, rec.addr);
		}
		else {
			emit1(OP_LDA, rec.addr);
		}
	}

	void storeFromAcc(int symIdx) {
		SymbolRecord& rec = symTable.getRecord(symIdx);
		if (rec.cls == SymbolClass::SHARED) {
			emit1(OP_STS, rec.addr);
		}
		else {
			emit1(OP_STA, rec.addr);
		}
	}

	void emitBinaryOp(int32_t vmOp, int arg1, int arg2, int result) {
		SymbolRecord& r2 = symTable.getRecord(arg2);
		int32_t rightAddr = r2.addr;

		// Ако десният операнд е SHARED, първо го копираме в частната служебна клетка
		if (r2.cls == SymbolClass::SHARED) {
			emit1(OP_LDS, r2.addr);
			emit1(OP_STA, scratchAddr);
			rightAddr = scratchAddr;
		}

		loadToAcc(arg1);
		emit1(vmOp, rightAddr);
		storeFromAcc(result);
	}

	void buildDataSegment() {
		auto& recs = symTable.getRecords();
		bool hasShared = false;
		bool hasXout = false;

		for (const auto& q : quads) {
			if (q.op == "xout") hasXout = true;
		}

		for (auto& rec : recs) {
			if (rec.cls == SymbolClass::PRIVATE_CLASS || rec.cls == SymbolClass::TEMP) {
				rec.addr = (int)dataWords.size();
				dataWords.push_back(0); // Нули за променливите и временните
			}
			else if (rec.cls == SymbolClass::CONST_CLASS) {
				rec.addr = (int)dataWords.size();
				dataWords.push_back((int32_t)rec.val); // Стойност на числовата константа
			}
			else if (rec.cls == SymbolClass::STRING_CONST) {
				rec.addr = (int)dataWords.size();
				// Премахваме външните ограничители '#'
				string content = rec.symbol;
				if (content.size() >= 2 && content.front() == '#' && content.back() == '#') {
					content = content.substr(1, content.size() - 2);
				}
				int charCount = 0;
				for (size_t i = 0; i < content.size(); ++i) {
					if (content[i] == '\\' && i + 1 < content.size() && content[i + 1] == 'n') {
						dataWords.push_back(10); // Поддръжка на \n в текст
						++i;
					}
					else {
						dataWords.push_back((int32_t)(unsigned char)content[i]);
					}
					++charCount;
				}
				rec.val = charCount; // Запазваме броя символи в rec.val
			}
			else if (rec.cls == SymbolClass::SHARED) {
				rec.addr = (int)externs.size();
				externs.push_back({ 1, rec.symbol });
				hasShared = true;
			}
			else if (rec.cls == SymbolClass::SEM) {
				rec.addr = (int)externs.size();
				externs.push_back({ 2, rec.symbol });
			}
		}

		if (hasShared) {
			scratchAddr = (int32_t)dataWords.size();
			dataWords.push_back(0);
		}
		if (hasXout) {
			newlineAddr = (int32_t)dataWords.size();
			dataWords.push_back(10); // ASCII '\n' за изпразване на изходния буфер
		}

		// Входната точка (entry point) е първата дума веднага след данните
		entry = (int32_t)dataWords.size();
	}

	void writeWord(ofstream& out, int32_t w) const {
		out.write(reinterpret_cast<const char*>(&w), sizeof(int32_t));
	}

public:
	CodeGenerator(SymbolTable& st, const vector<Quadruple>& q)
		: symTable(st), quads(q) {
	}

	void generate() {
		buildDataSegment();

		// quadToAddr[q] пази реалния относителен адрес (entry + offset) на началото на тетрада q
		vector<int32_t> quadToAddr(quads.size() + 1, 0);
		vector<pair<int, int>> pendingJumps; // (позиция в codeWords, номер на целева тетрада)

		for (size_t i = 0; i < quads.size(); ++i) {
			quadToAddr[i] = entry + (int32_t)codeWords.size();
			const Quadruple& q = quads[i];

			if (q.op == "+")       emitBinaryOp(OP_ADD, q.arg1, q.arg2, q.result);
			else if (q.op == "-")  emitBinaryOp(OP_SUB, q.arg1, q.arg2, q.result);
			else if (q.op == "*")  emitBinaryOp(OP_MUL, q.arg1, q.arg2, q.result);
			else if (q.op == "/")  emitBinaryOp(OP_DIV, q.arg1, q.arg2, q.result);
			else if (q.op == "<")  emitBinaryOp(OP_LT, q.arg1, q.arg2, q.result);
			else if (q.op == "<=") emitBinaryOp(OP_LE, q.arg1, q.arg2, q.result);
			else if (q.op == ">")  emitBinaryOp(OP_GT, q.arg1, q.arg2, q.result);
			else if (q.op == ">=") emitBinaryOp(OP_GE, q.arg1, q.arg2, q.result);
			else if (q.op == "?=") emitBinaryOp(OP_EQ, q.arg1, q.arg2, q.result);
			else if (q.op == "@=") emitBinaryOp(OP_NE, q.arg1, q.arg2, q.result);
			else if (q.op == "and") emitBinaryOp(OP_AND, q.arg1, q.arg2, q.result);
			else if (q.op == "or")  emitBinaryOp(OP_OR, q.arg1, q.arg2, q.result);
			else if (q.op == "uminus") {
				loadToAcc(q.arg1);
				emit0(OP_NEG);
				storeFromAcc(q.result);
			}
			else if (q.op == "not") {
				loadToAcc(q.arg1);
				emit0(OP_NOT);
				storeFromAcc(q.result);
			}
			else if (q.op == "=") {
				loadToAcc(q.arg1);
				storeFromAcc(q.result);
			}
			else if (q.op == "BRZ") {
				loadToAcc(q.arg2);
				int patchPos = emit1(OP_JZ, -1);
				pendingJumps.push_back({ patchPos, q.arg1 });
			}
			else if (q.op == "JMP") {
				int patchPos = emit1(OP_JMP, -1);
				pendingJumps.push_back({ patchPos, q.arg1 });
			}
			else if (q.op == "xin") {
				emit0(OP_IN);
				storeFromAcc(q.arg1);
			}
			else if (q.op == "xout") {
				SymbolRecord& r = symTable.getRecord(q.arg1);
				if (r.cls == SymbolClass::STRING_CONST) {
					for (int k = 0; k < r.val; ++k) {
						emit1(OP_LDA, r.addr + k);
						emit0(OP_OUTC);
					}
				}
				else {
					loadToAcc(q.arg1);
					emit0(OP_OUT);
				}
			}
			else if (q.op == "init") {
				loadToAcc(q.arg1);
				emit1(OP_SEMINIT, symTable.getRecord(q.result).addr);
			}
			else if (q.op == "wait") {
				emit1(OP_WAIT, symTable.getRecord(q.arg1).addr);
			}
			else if (q.op == "signal") {
				emit1(OP_SIGNAL, symTable.getRecord(q.arg1).addr);
			}
		}

		// Краят след последната тетрада сочи точно към HALT
		quadToAddr[quads.size()] = entry + (int32_t)codeWords.size();
		emit0(OP_HALT);

		// Backpatching на всички скокове/преходи (if, while, for) с точните адреси в image[]
		for (const auto& p : pendingJumps) {
			int patchPos = p.first;
			int targetQuad = p.second;
			codeWords[patchPos] = quadToAddr[targetQuad];
		}

		// Изчисляване на image size
		imageSize = entry + (int32_t)codeWords.size();
	}

	void writeVmxFile(const string& vmxFilename) const {
		ofstream out(vmxFilename, ios::binary);
		if (!out.is_open()) {
			throw runtime_error("Не може да се създаде изходен файл: " + vmxFilename);
		}

		// Заглавие (думи 0–5 по т. 7.2)
		const int32_t magic = (int32_t)('V') | ((int32_t)('M') << 8) | ((int32_t)('X') << 16) | ((int32_t)('1') << 24);
		const int32_t version = 1;
		const int32_t flags = 0;
		const int32_t externCount = (int32_t)externs.size();

		writeWord(out, magic);
		writeWord(out, version);
		writeWord(out, flags);
		writeWord(out, imageSize);
		writeWord(out, entry);
		writeWord(out, externCount);

		// Образец image[]: първо данните, после кодът
		for (int32_t w : dataWords) writeWord(out, w);
		for (int32_t w : codeWords) writeWord(out, w);

		// Таблица с външни имена externs[]
		for (const auto& ext : externs) {
			writeWord(out, ext.cls);
			writeWord(out, (int32_t)ext.name.size());
			for (unsigned char ch : ext.name) {
				writeWord(out, (int32_t)ch);
			}
		}

		out.close();
	}

	// Информация за генерирания .vmx модул
	void printSummary(const string& vmxFilename) const {
		cout << "\n=== Генериран .vmx модул ===" << endl;
		cout << "Файл:		" << vmxFilename << endl;
		cout << "entry_point:	" << entry << " думи" << endl;
		cout << "image_size:	" << imageSize << " думи" << endl;
		cout << "code_size:	" << codeWords.size() << " думи" << endl;
		cout << "data_size:	" << dataWords.size() << " думи" << endl;
		cout << "externals:	" << externs.size() << endl;
		cout << "----------------------------" << endl;
	}

	// Отпечатване на таблицата на външните имена (общи променливи и семафори)
	void printExterns() const {
		cout << "\n=== Таблица на външните имена ===" << endl;
		if (externs.empty()) {
			cout << "(няма външни имена)" << endl;
			return;
		}
		cout << left << setw(8) << "Индекс" << setw(12) << "Клас" << setw(10) << "Дължина" << "Име" << endl;
		cout << string(42, '-') << endl;
		for (size_t i = 0; i < externs.size(); ++i) {
			string clsName = (externs[i].cls == 1) ? "1 (SHARED)" : "2 (SEM)";
			cout << left
				<< setw(8) << i
				<< setw(12) << clsName
				<< setw(10) << externs[i].name.size()
				<< externs[i].name << endl;
		}
		cout << string(42, '-') << endl;
	}
};

int main() {
	system("chcp 1251 > nul");

	string filename;

	while (true) {
		cout << "\nLinklang Compiler" << endl;
		cout << "--------------------------------------------" << endl << endl;
		cout << "Enter <source.txt> (empty or exit to quit): ";

		getline(cin, filename);

		// Премахване на евентуални излишни интервали в началото и края
		filename.erase(0, filename.find_first_not_of(" \t\r\n"));
		filename.erase(filename.find_last_not_of(" \t\r\n") + 1);

		// Условие за изход от програмата
		if (filename.empty() || filename == "exit") {
			break;
		}

		// Инстанцираме таблицата тук, за да е празна за всеки нов файл
		SymbolTable symTable;

		try {
			Lexer lexer(filename, symTable);
			Parser parser(lexer, symTable);

			cout << "Компилиране на програмата..." << endl;
			parser.parseProgram();

			if (parser.hadError()) {
				cout << "\nГРЕШКА: Компилацията приключи с грешки. VMX модул няма да се генерира!" << endl;
			}
			else {
				cout << "\nУСПЕХ: Компилацията приключи без грешки!" << endl;

				// Генериране на байткод и запис на .vmx
				string vmxFilename = filename;
				size_t dotPos = vmxFilename.find_last_of('.');
				size_t slashPos = vmxFilename.find_last_of("/\\");
				if (dotPos != string::npos && (slashPos == string::npos || dotPos > slashPos)) {
					vmxFilename = vmxFilename.substr(0, dotPos) + ".vmx";
				}
				else {
					vmxFilename += ".vmx";
				}

				CodeGenerator codegen(symTable, parser.getQuads());
				codegen.generate();
				codegen.writeVmxFile(vmxFilename);
				codegen.printSummary(vmxFilename);
				//codegen.printExterns();
				//symTable.printTable();
			}

		}
		catch (const runtime_error& e) {
			// Прихваща критични грешки (напр. липсващ файл) и продължава цикъла
			cerr << "\nКРИТИЧНО ПРЕКЪСВАНЕ: " << e.what() << endl;
		}
	}

	return 0;
}
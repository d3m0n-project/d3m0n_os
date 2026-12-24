#ifndef STRING_HPP
#define STRING_HPP

#include "types.h"

/** @brief Owns a null-terminated character buffer and provides basic string operations. */
class string
{
private:
	char	*_data;
	size_t	_length;

public:
	static const size_t npos = static_cast<size_t>(-1);
	string(): _data(nullptr), _length(0)
	{}

	string(const char *str): _data(nullptr), _length(0)
	{
		if (!str)
			return;

		while (str[_length])
			++_length;

		_data = new char[_length + 1];

		for (size_t i = 0; i < _length; ++i)
			_data[i] = str[i];

		_data[_length] = '\0';
	}

	string(const char *str, size_t length): _data(new char[length + 1]), _length(length)
	{
		for (size_t i = 0; i < length; ++i)
			_data[i] = str[i];
		_data[length] = '\0';
	}

	string(size_t count, char value): _data(new char[count + 1]), _length(count)
	{
		for (size_t i = 0; i < count; ++i)
			_data[i] = value;
		_data[count] = '\0';
	}

	string(string &&other) noexcept: _data(other._data), _length(other._length)
	{
		other._data = nullptr;
		other._length = 0;
	}

	string(const string &other): _data(nullptr), _length(other._length)
	{
		if (!other._data)
			return;

		_data = new char[_length + 1];

		for (size_t i = 0; i < _length; ++i)
			_data[i] = other._data[i];

		_data[_length] = '\0';
	}

	string &operator=(const string &other)
	{
		char *copy;

		if (this == &other)
			return *this;

		copy = nullptr;

		if (other._data)
		{
			copy = new char[other._length + 1];

			for (size_t i = 0; i < other._length; ++i)
				copy[i] = other._data[i];

			copy[other._length] = '\0';
		}

		delete[] _data;
		_data = copy;
		_length = other._length;

		return *this;
	}

	string &operator=(string &&other) noexcept
	{
		if (this != &other)
		{
			delete[] _data;
			_data = other._data;
			_length = other._length;
			other._data = nullptr;
			other._length = 0;
		}
		return *this;
	}

	string operator+(const char *other) const { return *this + string(other); }
	friend string operator+(const char *left, const string &right) { return string(left) + right; }
	bool operator==(const string &other) const
	{
		if (_length != other._length) return false;
		for (size_t i = 0; i < _length; ++i) if (_data[i] != other._data[i]) return false;
		return true;
	}
	bool operator==(const char *other) const { return *this == string(other); }
	bool operator!=(const char *other) const { return !(*this == other); }
	size_t size() const { return _length; }
	bool empty() const { return _length == 0; }
	size_t find(const string &needle) const
	{
		if (needle._length == 0) return 0;
		for (size_t i = 0; i + needle._length <= _length; ++i)
		{
			size_t j = 0;
			while (j < needle._length && _data[i + j] == needle._data[j]) ++j;
			if (j == needle._length) return i;
		}
		return static_cast<size_t>(-1);
	}
	string substr(size_t start) const { return start < _length ? string(_data + start, _length - start) : string(); }
	string substr(size_t start, size_t count) const { return start < _length ? string(_data + start, count < _length - start ? count : _length - start) : string(); }
	size_t find(char needle, size_t start = 0) const
	{
		for (size_t i = start; i < _length; ++i) if (_data[i] == needle) return i;
		return npos;
	}
	char *begin() { return _data; }
	char *end() { return _data ? _data + _length : nullptr; }
	const char *begin() const { return _data; }
	const char *end() const { return _data ? _data + _length : nullptr; }
	char &front() { return _data[0]; }
	const char &front() const { return _data[0]; }
	char &back() { return _data[_length - 1]; }
	const char &back() const { return _data[_length - 1]; }
	void pop_back() { if (_length) { --_length; _data[_length] = '\0'; } }
	void erase(size_t position, size_t count = npos)
	{
		if (position >= _length) return;
		if (count > _length - position) count = _length - position;
		for (size_t i = position; i + count < _length; ++i) _data[i] = _data[i + count];
		_length -= count;
		_data[_length] = '\0';
	}
	char *erase(char *first, char *last)
	{
		size_t position = static_cast<size_t>(first - _data);
		size_t count = static_cast<size_t>(last - first);
		erase(position, count);
		return _data + position;
	}
	string &operator+=(char value)
	{
		char *data = new char[_length + 2];
		for (size_t i = 0; i < _length; ++i) data[i] = _data[i];
		data[_length] = value; data[_length + 1] = '\0';
		delete[] _data; _data = data; ++_length;
		return *this;
	}
	string &operator+=(const string &value) { *this = *this + value; return *this; }

	/** @brief Returns a new string containing the characters of both operands. */
	string operator+(const string &other) const
	{
		string result;
		size_t i;

		result._length = _length + other._length;
		result._data = new char[result._length + 1];

		for (i = 0; i < _length; ++i)
			result._data[i] = _data[i];

		for (i = 0; i < other._length; ++i)
			result._data[_length + i] = other._data[i];

		result._data[result._length] = '\0';

		return result;
	}

	~string()
	{
		delete[] _data;
	}

	/** @brief Returns the number of characters in the string. */
	size_t length() const
	{
		return _length;
	}

	const char *c_str() const
	{
		return _data ? _data : "";
	}

	char &operator[](size_t index)
	{
		return _data[index];
	}

	const char &operator[](size_t index) const
	{
		return _data[index];
	}
};


#endif

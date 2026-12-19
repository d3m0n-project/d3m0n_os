#ifndef VECTOR_HPP
#define VECTOR_HPP

#include "memory.h"
#include "stdlib.h"
#ifdef __cplusplus
#include "../string.hpp"
#endif

#ifdef __cplusplus
template <typename T>
class Vector
{
public:
	using size_type = size_t;

private:
	T*		data_;
	size_type size_;
	size_type capacity_;

	static T*	move_construct(T* dst, T* src)
	{
		return ::new(static_cast<void*>(dst))T(static_cast<T&&>(*src));
	}

public:
	Vector() : data_(nullptr), size_(0), capacity_(0) {}

	~Vector()
	{
		clear();
		free(data_);
	}

	Vector(const Vector&) = delete;
	Vector& operator=(const Vector&) = delete;

	Vector(Vector&& other) noexcept : data_(other.data_), size_(other.size_), capacity_(other.capacity_)
	{
		other.data_ = nullptr;
		other.size_ = 0;
		other.capacity_ = 0;
	}

	Vector& operator=(Vector&& other) noexcept
	{
		if (this != &other)
		{
			clear();
			free(data_);

			data_ = other.data_;
			size_ = other.size_;
			capacity_ = other.capacity_;

			other.data_ = nullptr;
			other.size_ = 0;
			other.capacity_ = 0;
		}
		return *this;
	}

	bool	reserve(size_type new_capacity)
	{
		if (new_capacity <= capacity_)
			return true;

		if (new_capacity > static_cast<size_type>(-1) / sizeof(T))
			return false;

		T* new_data = static_cast<T*>(
			malloc(new_capacity * sizeof(T)));

		if (new_data == nullptr)
			return false;

		for (size_type i = 0; i < size_; ++i)
			move_construct(new_data + i, data_ + i);

		for (size_type i = 0; i < size_; ++i)
			data_[i].~T();

		free(data_);

		data_ = new_data;
		capacity_ = new_capacity;
		return true;
	}

	bool push_back(const T& value)
	{
		if (size_ == capacity_)
		{
			size_type next = capacity_ ? capacity_ * 2 : 4;

			if (next < capacity_ || next > static_cast<size_type>(-1) / sizeof(T))
				return false;

			if (!reserve(next))
				return false;
		}

		::new (static_cast<void*>(data_ + size_)) T(value);
		++size_;
		return true;
	}

	bool	push_back(T&& value)
	{
		if (size_ == capacity_)
		{
			size_type next = capacity_ ? capacity_ * 2 : 4;

			if (next < capacity_ || next > static_cast<size_type>(-1) / sizeof(T))
				return false;

			if (!reserve(next))
				return false;
		}

		::new (static_cast<void*>(data_ + size_))
			T(static_cast<T&&>(value));

		++size_;
		return true;
	}

	void pop_back()
	{
		if (size_ != 0)
		{
			--size_;
			data_[size_].~T();
		}
	}

	void clear()
	{
		while (size_ != 0)
		{
			--size_;
			data_[size_].~T();
		}
	}

	T& operator[](size_type index)
	{
		return data_[index];
	}

	const T& operator[](size_type index) const
	{
		return data_[index];
	}

	T* data()					{ return data_; }
	const T* data() const		{ return data_; }

	size_type size() const		{ return size_; }
	size_type capacity() const	{ return capacity_; }
	bool empty() const			{ return size_ == 0; }
	T* begin() { return data_; }
	T* end() { return data_ + size_; }
	const T* begin() const { return data_; }
	const T* end() const { return data_ + size_; }
	T& back() { return data_[size_ - 1]; }
	void erase(T* first, T* last) { size_type start = first - data_; size_type finish = last - data_; if (finish > size_) finish = size_; while (finish < size_) { data_[start++] = static_cast<T&&>(data_[finish++]); } while (size_ > start) pop_back(); }
	void insert(T* position, const T& value) { size_type index = position - data_; if (size_ == capacity_ && !reserve(capacity_ ? capacity_ * 2 : 4)) return; for (size_type i = size_; i > index; --i) { ::new (static_cast<void*>(data_ + i)) T(static_cast<T&&>(data_[i - 1])); data_[i - 1].~T(); } ::new (static_cast<void*>(data_ + index)) T(value); ++size_; }
	template <typename I> void insert(T* position, I first, I last) { size_type index = position - data_; while (first != last) { insert(data_ + index, *first); ++index; ++first; } }
};
template <typename T> using vector = Vector<T>;
template <typename K, typename V> class map { struct Item { K first; V second; Item(const K& k,const V& v):first(k),second(v){} }; Vector<Item> d_; public: using iterator=Item*; using const_iterator=const Item*; iterator begin(){return d_.begin();} iterator end(){return d_.end();} const_iterator begin()const{return d_.begin();} const_iterator end()const{return d_.end();} iterator find(const K& k){for(iterator i=begin();i!=end();++i)if(i->first==k)return i;return end();} const_iterator find(const K& k)const{for(const_iterator i=begin();i!=end();++i)if(i->first==k)return i;return end();} V& operator[](const K& k){iterator i=find(k);if(i==end()){d_.push_back(Item(k,V()));i=end()-1;}return i->second;} };
template <typename T> class shared_ptr { template<typename U> friend class shared_ptr; T* p_; unsigned* n_; void drop(){if(n_&&!--*n_){delete p_;delete n_;}} public: shared_ptr():p_(nullptr),n_(nullptr){} explicit shared_ptr(T* p):p_(p),n_(p?new unsigned(1):nullptr){} shared_ptr(const shared_ptr& o):p_(o.p_),n_(o.n_){if(n_)++*n_;} template<typename U> shared_ptr(const shared_ptr<U>& o):p_(o.get()),n_(o.n_){if(n_)++*n_;} template<typename U> shared_ptr(const shared_ptr<U>& o,T* p):p_(p),n_(o.n_){if(n_)++*n_;} shared_ptr(shared_ptr&& o):p_(o.p_),n_(o.n_){o.p_=nullptr;o.n_=nullptr;} ~shared_ptr(){drop();} shared_ptr& operator=(const shared_ptr& o){if(this!=&o){drop();p_=o.p_;n_=o.n_;if(n_)++*n_;}return *this;} T* get()const{return p_;} T* operator->()const{return p_;} T& operator*()const{return *p_;} operator bool()const{return p_!=nullptr;} bool operator!()const{return !p_;} };
template<typename T> class weak_ptr { shared_ptr<T> p_; public: weak_ptr(){} weak_ptr(const shared_ptr<T>& p):p_(p){} weak_ptr& operator=(const shared_ptr<T>& p){p_=p;return *this;} void reset(){p_=shared_ptr<T>();} shared_ptr<T> lock()const{return p_;} };
template<typename T> class enable_shared_from_this { public: shared_ptr<T> shared_from_this(){return shared_ptr<T>(static_cast<T*>(this));} };
template<typename T> class unique_ptr { T* p_; public: explicit unique_ptr(T* p=nullptr):p_(p){} ~unique_ptr(){destroy(p_);} unique_ptr(const unique_ptr&)=delete; T* operator->()const{return p_;} private: static void destroy(T* p){delete p;} };
template<typename T,typename... A> shared_ptr<T> make_shared(A&&... a){return shared_ptr<T>(new T(static_cast<A&&>(a)...));}
template<typename T,typename... A> unique_ptr<T> make_unique(A&&... a){return unique_ptr<T>(new T(static_cast<A&&>(a)...));}
template<typename T,typename U> shared_ptr<T> dynamic_pointer_cast(const shared_ptr<U>& p){T* q=dynamic_cast<T*>(p.get());return q?shared_ptr<T>(p,q):shared_ptr<T>();}
template<typename T,typename P> T* find_if(T* a,T* b,P p){for(;a!=b;++a)if(p(*a))return a;return b;}
template<typename T,typename P> T* remove_if(T* a,T* b,P p){T* o=a;for(;a!=b;++a)if(!p(*a)){if(o!=a)*o=static_cast<T&&>(*a);++o;}return o;}
#endif

#endif

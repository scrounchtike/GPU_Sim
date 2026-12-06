
#ifndef VECTOR3_HPP
#define VECTOR3_HPP

#include <math.h>
#include <iostream>

#include "Vector2.hpp"

#include "../include/fpm/fixed.hpp"
#include "../include/fpm/math.hpp"
#include "../include/fpm/ios.hpp"

using fxp16 = fpm::fixed<std::int16_t, std::int32_t, 14>; // Q1.1.14
using fxp16_16 = fpm::fixed<std::uint32_t, std::uint64_t, 16>; // Q16.16 unsigned
using fxp32 = fpm::fixed<std::int32_t, std::int64_t, 8>; // Q24.8

class Vector3_int16_t {
public:
	int16_t x, y, z;
	Vector3_int16_t() : x(0), y(0), z(0) { }
	Vector3_int16_t(int16_t x, int16_t y, int16_t z)
	: x(x), y(y), z(z) {}
	
	Vector3_int16_t operator+(Vector3_int16_t v) const { Vector3_int16_t temp; temp.x = x + v.x; temp.y = y + v.y; temp.z = z + v.z; return temp; }
};
typedef Vector3_int16_t Vec3_x16;

class Vector3_fxp1_1_14 {
public:
	fxp16 x, y, z;
	Vector3_fxp1_1_14() : x(fxp16{0}), y(fxp16{0}), z(fxp16{0}) { }
	Vector3_fxp1_1_14(fxp16 x, fxp16 y, fxp16 z)
	: x(x), y(y), z(z) {}
	
	fxp16 operator[](int index) const {
		if (index == 0)
			return x;
		else if (index == 1)
			return y;
		else if (index == 2)
			return z;
		return x;
	}
	fxp16& operator[](int index) {
		if (index == 0)
			return x;
		else if (index == 1)
			return y;
		else if (index == 2)
			return z;
		return x;
	}
	Vector3_fxp1_1_14 operator+(Vector3_fxp1_1_14 v) const { Vector3_fxp1_1_14 temp; temp.x = x + v.x; temp.y = y + v.y; temp.z = z + v.z; return temp; }
	Vector3_fxp1_1_14 operator*(fxp16 s) const { Vector3_fxp1_1_14 temp; temp.x = x * s; temp.y = y * s; temp.z = z * s; return temp; }
};
typedef Vector3_fxp1_1_14 Vec3fxp16;

class Vector3_fxp24_8 {
public:
	fxp32 x, y, z;
	Vector3_fxp24_8() : x(fxp32{0}), y(fxp32{0}), z(fxp32{0}) { }
	Vector3_fxp24_8(fxp32 x, fxp32 y, fxp32 z)
	: x(x), y(y), z(z) {}
	
	fxp32 operator[](int index) const {
		if (index == 0)
			return x;
		else if (index == 1)
			return y;
		else if (index == 2)
			return z;
		return x;
	}
	fxp32& operator[](int index) {
		if (index == 0)
			return x;
		else if (index == 1)
			return y;
		else if (index == 2)
			return z;
		return x;
	}
	Vector3_fxp24_8 operator+(Vector3_fxp24_8 v) const { Vector3_fxp24_8 temp; temp.x = x + v.x; temp.y = y + v.y; temp.z = z + v.z; return temp; }
	Vector3_fxp24_8 operator*(fxp32 s) const { Vector3_fxp24_8 temp; temp.x = x * s; temp.y = y * s; temp.z = z * s; return temp; }
};
typedef Vector3_fxp24_8 Vec3fxp32;

class Vector3i {
public:
	int x, y, z;
	Vector3i() : x(0), y(0), z(0) { }
	Vector3i(int x) : x(x), y(x), z(x) { }
	Vector3i(int x, int y, int z) : x(x), y(y), z(z) {
	}
	
	void print(){
		std::cout << x << " " << y << " " << z << std::endl;
	}
	bool equals(Vector3i other) {
		return x == other.x && y == other.y && z == other.z;
	}
	float getLength() const {
		return sqrt(x*x + y*y + z*z);
	}
	float getSqLength() const {
		return x*x + y*y + z*z;
	}
	Vector3i& normalize() {
		float length = getLength();
		x /= length;
		y /= length;
		z /= length;
		return *this;
	}
	Vector3i getNormalized() {
		Vector3i result;
		float length = getLength();
		result.x = x / length;
		result.y = y / length;
		result.z = z / length;
		return result;
	}
	Vector3i getAbs() {
		Vector3i result;
		result.x = std::abs(x);
		result.y = std::abs(y);
		result.z = std::abs(z);
		return result;
	}
	Vector2 xy() const { return Vector2(x, y); }
	Vector2i xyi() const { return Vector2i((int)x, (int)y); }
	Vector2 xz() const { return Vector2(x, z); }
	Vector2 yz() const { return Vector2(y, z); }
	int operator[](int index) const {
		if (index == 0)
			return x;
		else if (index == 1)
			return y;
		else if (index == 2)
			return z;
		return x;
	}
	int& operator[](int index) {
		if (index == 0)
			return x;
		else if (index == 1)
			return y;
		else if (index == 2)
			return z;
		return x;
	}
	Vector3i& operator+=(Vector3i v) { x += v.x; y += v.y; z += v.z; return *this; }
	Vector3i& operator-=(Vector3i v) { x -= v.x; y -= v.y; z -= v.z; return *this; }
	Vector3i& operator+=(int s) { x += s; y += s; z += s; return *this; }
	Vector3i& operator-=(int s) { x -= s; y -= s; z -= s; return *this; }
	Vector3i& operator*=(int s) { x *= s; y *= s; z *= s; return *this; }
	Vector3i& operator/=(int s) { x /= s; y /= s; z /= s; return *this; }
	Vector3i operator-() {
		Vector3i temp;
		temp.x = -x;
		temp.y = -y;
		temp.z = -z;
		return temp;
	}
	Vector3i operator+(Vector3i v) const { Vector3i temp; temp.x = x + v.x; temp.y = y + v.y; temp.z = z + v.z; return temp; }
	Vector3i operator-(Vector3i v) const { Vector3i temp; temp.x = x - v.x; temp.y = y - v.y; temp.z = z - v.z; return temp; }
	//Element-wise proudct
	Vector3i mul(Vector3i v) {
		Vector3i temp;
		temp.x = x * v.x;
		temp.y = y * v.y;
		temp.z = z * v.z;
		return temp;
	}
	Vector3i div(Vector3i v) {
		Vector3i temp;
		temp.x = x / v.x;
		temp.y = y / v.y;
		temp.z = z / v.z;
		return temp;
	}

	Vector3i operator+(int s) const { Vector3i temp; temp.x = x + s; temp.y = y + s; temp.z = z + s; return temp; }
	Vector3i operator-(int s) const { Vector3i temp; temp.x = x - s; temp.y = y - s; temp.z = z - s; return temp; }
	Vector3i operator*(int s) const { Vector3i temp; temp.x = x * s; temp.y = y * s; temp.z = z * s; return temp; }
	Vector3i operator/(int s) const { Vector3i temp; temp.x = x / s; temp.y = y / s; temp.z = z / s; return temp; }
	friend float dot(const Vector3i& v1, const Vector3i& v2) {
		return v1.x*v2.x + v1.y*v2.y + v1.z*v2.z;
	}
	friend Vector3i cross(const Vector3i& v1, const Vector3i& v2) {
		Vector3i temp;
		temp.x = v1.y*v2.z - v1.z*v2.y;
		temp.y = v1.z*v2.x - v1.x*v2.z;
		temp.z = v1.x*v2.y - v1.y*v2.x;
		return temp;
	}
	bool isNull() {
		return x == y && y == z && z == 0;
	}
};

class Vector3 {
public:
	float x, y, z;
	Vector3() : x(0), y(0), z(0) { }
	Vector3(float x) : x(x), y(x), z(x) { }
	Vector3(float x, float y, float z) : x(x), y(y), z(z) {
	}
	
	void print(){
		std::cout << x << " " << y << " " << z << std::endl;
	}
	bool equals(Vector3 other) {
		return x == other.x && y == other.y && z == other.z;
	}
	float getLength() const {
		return sqrt(x*x + y*y + z*z);
	}
	float getSqLength() const {
		return x*x + y*y + z*z;
	}
	Vector3& normalize() {
		float length = getLength();
		x /= length;
		y /= length;
		z /= length;
		return *this;
	}
	Vector3 getNormalized() {
		Vector3 result;
		float length = getLength();
		result.x = x / length;
		result.y = y / length;
		result.z = z / length;
		return result;
	}
	Vector3 getAbs() {
		Vector3 result;
		result.x = fabs(x);
		result.y = fabs(y);
		result.z = fabs(z);
		return result;
	}
	Vector2 xy() const { return Vector2(x, y); }
	Vector2i xyi() const { return Vector2i((int)x, (int)y); }
	Vector2 xz() const { return Vector2(x, z); }
	Vector2 yz() const { return Vector2(y, z); }
	float operator[](int index) const {
		if (index == 0)
			return x;
		else if (index == 1)
			return y;
		else if (index == 2)
			return z;
		return x;
	}
	float& operator[](int index) {
		if (index == 0)
			return x;
		else if (index == 1)
			return y;
		else if (index == 2)
			return z;
		return x;
	}
	Vector3& operator+=(Vector3 v) { x += v.x; y += v.y; z += v.z; return *this; }
	Vector3& operator-=(Vector3 v) { x -= v.x; y -= v.y; z -= v.z; return *this; }
	Vector3& operator+=(float s) { x += s; y += s; z += s; return *this; }
	Vector3& operator-=(float s) { x -= s; y -= s; z -= s; return *this; }
	Vector3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
	Vector3& operator/=(float s) { x /= s; y /= s; z /= s; return *this; }
	Vector3 operator-() {
		Vector3 temp;
		temp.x = -x;
		temp.y = -y;
		temp.z = -z;
		return temp;
	}
	Vector3 operator+(Vector3 v) const { Vector3 temp; temp.x = x + v.x; temp.y = y + v.y; temp.z = z + v.z; return temp; }
	Vector3 operator-(Vector3 v) const { Vector3 temp; temp.x = x - v.x; temp.y = y - v.y; temp.z = z - v.z; return temp; }
	//Element-wise proudct
	Vector3 mul(Vector3 v) {
		Vector3 temp;
		temp.x = x * v.x;
		temp.y = y * v.y;
		temp.z = z * v.z;
		return temp;
	}
	Vector3 div(Vector3 v) {
		Vector3 temp;
		temp.x = x / v.x;
		temp.y = y / v.y;
		temp.z = z / v.z;
		return temp;
	}

	Vector3 operator+(float s) const { Vector3 temp; temp.x = x + s; temp.y = y + s; temp.z = z + s; return temp; }
	Vector3 operator-(float s) const { Vector3 temp; temp.x = x - s; temp.y = y - s; temp.z = z - s; return temp; }
	Vector3 operator*(float s) const { Vector3 temp; temp.x = x * s; temp.y = y * s; temp.z = z * s; return temp; }
	Vector3 operator/(float s) const { Vector3 temp; temp.x = x / s; temp.y = y / s; temp.z = z / s; return temp; }
	friend float dot(const Vector3& v1, const Vector3& v2) {
		return v1.x*v2.x + v1.y*v2.y + v1.z*v2.z;
	}
	friend Vector3 cross(const Vector3& v1, const Vector3& v2) {
		Vector3 temp;
		temp.x = v1.y*v2.z - v1.z*v2.y;
		temp.y = v1.z*v2.x - v1.x*v2.z;
		temp.z = v1.x*v2.y - v1.y*v2.x;
		return temp;
	}
	bool isNull() {
		return x == y && y == z && z == 0;
	}
};

typedef Vector3 Vec3;
typedef Vector3i Vec3i;

#endif

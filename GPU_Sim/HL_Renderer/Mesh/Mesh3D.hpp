
#ifndef Mesh3D_hpp
#define Mesh3D_hpp

#include <stdio.h>

#include <vector>
#include <string>

#include "../../math.hpp"

struct Mesh3D
{
	std::vector<Vec3> vertices;
	std::vector<Vec2> uvs;
	std::vector<Vec3> normals;
	std::vector<Vec3> colors;
    //std::vector<Vec3i> colors;
};

Mesh3D LoadOBJFile(std::string inputfile);


#endif /* Mesh3D_hpp */

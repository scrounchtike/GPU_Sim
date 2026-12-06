
#include "Mesh3D.hpp"

#include <iostream>

#define TINYOBJLOADER_IMPLEMENTATION
#include "../../include/tiny_obj_loader.h"


Mesh3D LoadOBJFile(std::string inputfile)
{
	Mesh3D mesh;
	
	// std::string inputfile = "/Users/Marc/Downloads/sphere.obj";
	// std::string inputfile = "/Users/Marc/Downloads/low-poly-sphere.obj";
	// std::string inputfile = "/Users/Marc/Documents/workspace/Lümax Demo/res/meshes/sorted_meshes/bunny.obj";
	// std::string inputfile = "/Users/Marc/Emacs/OpenGL_Engine/res/models/cube.obj";
	// std::string inputfile = "/Users/Marc/Downloads/tinyobjloader-release/models/usemtl-issue-68.obj";
	tinyobj::ObjReaderConfig reader_config;
	reader_config.mtl_search_path = "./"; // Path to material files
	tinyobj::ObjReader reader;
	if (!reader.ParseFromFile(inputfile, reader_config))
	{
	  if (!reader.Error().empty())
	  {
		  std::cerr << "TinyObjReader: " << reader.Error() << std::endl;
	  }
		assert(false);
	}
	
	if (!reader.Warning().empty())
	{
		std::cout << "TinyObjReader: " << reader.Warning() << std::endl;
	}
	
	auto& attrib = reader.GetAttrib();
	auto& shapes = reader.GetShapes();
	auto& materials = reader.GetMaterials();
	
	// Loop over shapes
	for (size_t s = 0; s < shapes.size(); s++)
	{
		// Loop over faces(polygon)
		size_t index_offset = 0;
		for (size_t f = 0; f < shapes[s].mesh.num_face_vertices.size(); f++)
		{
			size_t fv = size_t(shapes[s].mesh.num_face_vertices[f]);

			// Loop over vertices in the face.
			for (size_t v = 0; v < fv; v++)
			{
				// access to vertex
				tinyobj::index_t idx = shapes[s].mesh.indices[index_offset + v];
				float vx = (float)attrib.vertices[3*size_t(idx.vertex_index)+0];
				float vy = (float)attrib.vertices[3*size_t(idx.vertex_index)+1];
				float vz = (float)attrib.vertices[3*size_t(idx.vertex_index)+2];
				mesh.vertices.push_back(Vec3(vx, vy, vz));

				// Check if `normal_index` is zero or positive. negative = no normal data
				if (idx.normal_index >= 0)
				{
					float nx = (float)attrib.normals[3*size_t(idx.normal_index)+0];
					float ny = (float)attrib.normals[3*size_t(idx.normal_index)+1];
					float nz = (float)attrib.normals[3*size_t(idx.normal_index)+2];
					// mesh.normals_fxp.push_back(Vec3fxp16(fxp16{nx}, fxp16{ny}, fxp16{nz}));
					mesh.normals.push_back(Vec3(nx, ny, nz));
				}

				// Check if `texcoord_index` is zero or positive. negative = no texcoord data
				if (idx.texcoord_index >= 0)
				{
					float tx = (float)attrib.texcoords[2*size_t(idx.texcoord_index)+0];
					float ty = (float)attrib.texcoords[2*size_t(idx.texcoord_index)+1];
					mesh.uvs.push_back(Vec2(tx, ty));
				}

				// Optional: vertex colors
				// tinyobj::real_t red   = attrib.colors[3*size_t(idx.vertex_index)+0];
				// tinyobj::real_t green = attrib.colors[3*size_t(idx.vertex_index)+1];
				// tinyobj::real_t blue  = attrib.colors[3*size_t(idx.vertex_index)+2];
			}
			index_offset += fv;

			// per-face material
			shapes[s].mesh.material_ids[f];
		}
	}
	
	return mesh;
}


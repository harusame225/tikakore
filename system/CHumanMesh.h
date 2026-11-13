#pragma once

#include "CMesh.h"

class CHumanMesh : public CMesh
{
public:
    void Init(Color color);

private:
    static constexpr unsigned int CYLINDER_DIVISIONS = 10;

    void AddCapsule(float radius, float cylinderHeight, Color color,
        float offsetX, float offsetY, float offsetZ, float rotZDegrees, float rotXDegrees,
        int divX, int divY, int joint);
};

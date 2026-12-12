RaytracingAccelerationStructure scene : register(t1);
ByteAddressBuffer vertices : register(t0);
RWByteAddressBuffer visibility_buffer : register(u0);

cbuffer ShadowParameters : register(b0) {
    uint vertex_count;
    uint vertex_stride;
    float2 light_direction_xy;
    uint light_direction_z_bits;
};

struct ShadowPayload {
    uint visible;
};

[shader("raygeneration")]
void RayGen() {
    uint index = DispatchRaysIndex().x;
    if (index >= vertex_count) return;
    uint offset = index * vertex_stride;
    float3 position = asfloat(vertices.Load3(offset));
    float3 normal = normalize(asfloat(vertices.Load3(offset + 12)));
    float3 light_direction = float3(light_direction_xy, asfloat(light_direction_z_bits));
    RayDesc ray;
    ray.Origin = position + normal * 0.001;
    ray.Direction = normalize(light_direction);
    ray.TMin = 0.001;
    ray.TMax = 10000.0;
    ShadowPayload payload = {1};
    TraceRay(scene, RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH, 0xff,
             0, 1, 0, ray, payload);
    visibility_buffer.Store(index * 4, payload.visible);
}

[shader("miss")]
void Miss(inout ShadowPayload payload) {
    payload.visible = 1;
}

[shader("closesthit")]
void ClosestHit(inout ShadowPayload payload,
                BuiltInTriangleIntersectionAttributes attributes) {
    payload.visible = 0;
}

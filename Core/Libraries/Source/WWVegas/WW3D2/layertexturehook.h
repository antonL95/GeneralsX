#pragma once

struct IDirect3DBaseTexture9;

void Layer_Effect_Texture_Created(IDirect3DBaseTexture9 *texture);
void Layer_Effect_Texture_Written(IDirect3DBaseTexture9 *texture, unsigned level);

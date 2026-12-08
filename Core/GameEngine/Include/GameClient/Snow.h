/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// FILE: Snow.h /////////////////////////////////////////////////////////

#pragma once

#include "Common/SubsystemInterface.h"
#include "Common/Overridable.h"
#include "Common/Override.h"
#include "GameClient/ClientRandomValue.h"
#include "Lib/Coord2D.h"
#include "Lib/RGBColor.h"
#include "WWMath/vector3.h"
#include "WWMath/vector4.h"

#include <array>
#include <optional>

class INI;

struct RetailWeatherPreset
{
	AsciiString sound;
	Bool hasLightning = FALSE;
};

//-------------------------------------------------------------------------------------------------
/** This structure keeps the transparency and vertex settings, which are the same regardless of the
		time of day. They can be overridden on a per-map basis. */
//-------------------------------------------------------------------------------------------------
class WeatherSetting : public Overridable
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( WeatherSetting, "WeatherSetting"  )

	public:
		AsciiString m_snowTexture;
		Real	m_snowFrequencyScaleX;	///<used to adjust snow position.
		Real	m_snowFrequencyScaleY;	///<used to adjust snow position.
		Real	m_snowAmplitude;		///<used to adjust amount of of snow movement. (in world units)
		Real	m_snowPointSize;		///<used to control hardware point-sprite size. (in arbitrary units - see DX SDK Docs).
		Real	m_snowMaxPointSize;		///<used to control maximum size (in pixels) of point sprite.
		Real	m_snowMinPointSize;		///<used to control the minimum size (in piexels) of point sprite.
		Real	m_snowQuadSize;			///<used to control quad size when no hardware point sprites. (world width/height of quad)
		Real	m_snowBoxDimensions;	///<used to set dimensions of box surrounding camera. (world units)
		Real	m_snowBoxDensity;		///<used to control how many emitters are present per world unit
		Real	m_snowVelocity;			///<used to set speed at which snow falls (world units/sec).
		Bool    m_usePointSprites;		///<used to disable hardware point-sprite support.
		Bool	m_snowEnabled;			///<enable/disable snow on the map.
		Bool	m_isSnowing = FALSE;
		Real	m_snowBoxHeight = 200.0f;
		Real	m_snowSpacing = 50.0f;
		Int		m_numberTiles = 4;
		Real	m_snowSpeed = 100.0f;
		Coord2D	m_snowXYSpeed = {};
		Bool	m_lightningEnabled = FALSE;
		Real	m_lightningFactor[2] = {};
		Int		m_lightningDuration = LOGICFRAMES_PER_SECOND;
		Real	m_lightningChance = 0.0f;
		Bool	m_spellEnabled = TRUE;
		Int		m_spellDuration = (LOGICFRAMES_PER_SECOND * 20) / 3;
		Coord2D	m_rampControl = { 0.3f, 0.7f };
		Coord2D	m_rampSpeed = { 0.0f, 100.0f };
		Coord2D	m_rampSpacing = { 50.0f, 20.0f };
		Bool	m_hardwareFogEnable = FALSE;
		RGBColor m_hardwareFogColor = {};
		Real	m_hardwareFogStart = 300.0f;
		Real	m_hardwareFogEnd = 1500.0f;
		Coord2D	m_cloudTextureSize = {};
		Coord2D	m_cloudOffsetPerSecond = {};
		AsciiString m_cloudEffectTexture;
		AsciiString m_darkCloudTexture;
		Real m_cloudEffectAngle = 0.0f;
		std::optional<Real> m_cloudScrollSpeed;
		RGBColor m_cloudDarkeningFactor = {};
		Real	m_cloudDarkeningRate = 255.0f;
		Real	m_cloudLighteningRate = 255.0f;
		std::array<RetailWeatherPreset, 5> m_retailPresets{};
		Real m_cloudLightningChance = 0.0f;
		GameClientRandomVariable m_cloudLightningDuration{};
		GameClientRandomVariable m_cloudLightningIntensity{};
		Bool m_jitterCloudLightningIntensity = FALSE;
		Bool m_jitterCloudLightningPosition = FALSE;
		Bool m_cloudLightningShadows = FALSE;
		Real m_cloudLightningFrequency = 0.0f;
		RGBColor m_cloudLightningShadowColor = {};
		Real m_cloudLightningShadowIntensity = 0.0f;
		std::array<Coord2D, 3> m_cloudLightningLightPositions{};
		AsciiString m_cloudLightningFX;

		static void parseRetailPreset(INI* ini);

	public:
		WeatherSetting()
		{
			m_snowTexture = "EXSnowFlake.tga";
			m_snowFrequencyScaleX=0.0533f;
			m_snowFrequencyScaleY=0.0275f;
			m_snowAmplitude=5.0f;
			m_snowPointSize=1.0f;
			m_snowQuadSize=0.5f;
			m_snowBoxDimensions=200;
			m_snowBoxDensity=1;
			m_snowVelocity=4;
			m_usePointSprites=TRUE;
			m_snowEnabled=FALSE;
			m_snowMaxPointSize=64.0f;
			m_snowMinPointSize=0.0f;
		}

		static const FieldParse m_weatherSettingFieldParseTable[];		///< the parse table for INI definition

		/// Get the INI parsing table for loading
		const FieldParse *getFieldParse() const { return m_weatherSettingFieldParseTable; }
};

EMPTY_DTOR(WeatherSetting)

extern OVERRIDE<WeatherSetting> TheWeatherSetting;

class SnowManager : public SubsystemInterface
{
  public :
	  enum{
		 SNOW_NOISE_X=64,			//dimensions table holding noise function used for initial snow positions.
		 SNOW_NOISE_Y=64,			//dimensions table holding noise function used for initial snow positions.
	  };

	 SnowManager();
	virtual ~SnowManager() override;

	virtual void init() override;
	virtual void reset() override;
	virtual void updateIniSettings ();
	void setVisible(Bool showWeather);
	Bool isRetailCloudyActive() const { return m_retailWeather && m_cloudyDarkness > 0.0f; }
	Real getRetailCloudyDarkness() const { return m_retailWeather ? m_cloudyDarkness : 0.0f; }
	RGBColor getRetailCloudyLightScale() const;
	Real getRetailLightningIntensity() const { return m_lightningTicks > 0 ? m_lightningIntensity : 0.0f; }
	Bool getRetailLightningShadowRay(Vector3 &ray) const;
	Bool getRetailLightningShadowColor(UnsignedInt &color) const;

	struct RenderSnapshot
	{
		Bool cloudyActive = FALSE;
		RGBColor cloudyLightScale = {1.0f, 1.0f, 1.0f};
		Real lightningIntensity = 0.0f;
		Bool hasLightningShadowRay = FALSE;
		Vector3 lightningShadowRay = {0.0f, 0.0f, 0.0f};
		Bool hasLightningShadowColor = FALSE;
		UnsignedInt lightningShadowColor = 0;
		Bool visible = TRUE;
	};

	static void prepareDrawSnapshot();
	static void resetDrawSnapshot();
	static const RenderSnapshot& drawSnapshot();

  protected :

	Bool isPrecipitationEnabled() const;
	Bool isRetailSpellRainActive() const { return m_spellRainActive || m_spellRainTicks > 0; }
	void updateRetailSpellRain();
	void updateRetailCloudy();

	Bool				m_retailWeather;
	Real				*m_startingHeights;
	Real				m_time;	///<time elapsed since it started snowing.
	Real				m_velocity;	///<positive velocity of falling snow
	Real				m_fullTimePeriod;	///<time for snow to complete a full animation cycle.
	Real				m_frequencyScaleX;	///<used to adjust snow position.
	Real				m_frequencyScaleY;	///<used to adjust snow position.
	Real				m_amplitude;		///<used to adjust amount of of snow movement.
	Real				m_pointSize;		///<used to control hardware point-sprite size.
	Real				m_maxPointSize;		///<used to control maximum pixel size of sprites.
	Real				m_minPointSize;		///<used to control minimum pixel size of sprites.
	Real				m_quadSize;			///<used to control quad size when no hardware point sprites.
	Real				m_boxDimensions;	///<used to set dimensions of box surrounding camera.
	Real				m_emitterSpacing;		///<used to control how many emitters are present per world unit
	Bool				m_isVisible;
	Real				m_cloudyDarkness = 0.0f;

 private:
	void resetRetailSpellRain();
	void setRetailFallParameters(Real spacing, Real velocity);
	void updateRetailWeatherPresentation(Int state, UnsignedInt frame);
	void stopRetailWeatherSound();

	Bool m_spellRainActive = FALSE;
	Int m_spellRainTicks = 0;
	Int m_weatherPreset = -1;
	UnsignedInt m_weatherSoundHandle = 0;
	UnsignedInt m_lastWeatherPresentationFrame = 0;
	UnsignedInt m_lightningTicks = 0;
	UnsignedInt m_lightningRolls = 0;
	Real m_lightningIntensity = 0.0f;
	Bool m_lightningShadowActive = FALSE;
	Vector3 m_lightningShadowRay{};
	UnsignedInt m_lightningShadowColor = 0;
	void pickRetailLightningShadowRay();
	void endRetailLightning();
};

extern SnowManager *TheSnowManager;  ///< the ray effects singleton external

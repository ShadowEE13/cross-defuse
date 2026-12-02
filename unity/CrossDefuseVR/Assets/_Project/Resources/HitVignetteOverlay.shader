Shader "CrossDefuse/Hit Vignette Overlay"
{
    Properties
    {
        _HitColor ("Hit Color", Color) = (1, 0.08, 0.04, 0)
    }

    SubShader
    {
        Tags { "RenderPipeline" = "UniversalPipeline" "Queue" = "Overlay" "RenderType" = "Transparent" }

        Pass
        {
            Name "Hit Vignette"
            Tags { "LightMode" = "SRPDefaultUnlit" }
            Cull Off
            ZTest Always
            ZWrite Off
            Blend SrcAlpha OneMinusSrcAlpha
            ColorMask RGB

            HLSLPROGRAM
            #pragma vertex Vert
            #pragma fragment Frag
            #pragma multi_compile_instancing
            #include "Packages/com.unity.render-pipelines.universal/ShaderLibrary/Core.hlsl"

            CBUFFER_START(UnityPerMaterial)
            half4 _HitColor;
            CBUFFER_END

            struct Attributes
            {
                float4 positionOS : POSITION;
                float2 uv : TEXCOORD0;
                UNITY_VERTEX_INPUT_INSTANCE_ID
            };

            struct Varyings
            {
                float4 positionCS : SV_POSITION;
                float2 uv : TEXCOORD0;
                UNITY_VERTEX_OUTPUT_STEREO
            };

            Varyings Vert(Attributes input)
            {
                Varyings output = (Varyings)0;
                UNITY_SETUP_INSTANCE_ID(input);
                UNITY_INITIALIZE_VERTEX_OUTPUT_STEREO(output);
                // 在每個眼睛的畫面上使用同一組標準化座標。
                output.positionCS = float4(input.positionOS.xy * 2.0, 0.5, 1.0);
                output.uv = input.uv;
                return output;
            }

            half4 Frag(Varyings input) : SV_Target
            {
                UNITY_SETUP_STEREO_EYE_INDEX_POST_VERTEX(input);
                float2 distanceFromCenter = abs(input.uv * 2.0 - 1.0);
                float edge = max(distanceFromCenter.x, distanceFromCenter.y);
                // 中央保持透明，靠近畫面邊緣才疊上紅色。
                half opacity = smoothstep(0.68, 1.0, edge) * _HitColor.a;
                return half4(_HitColor.rgb, opacity);
            }
            ENDHLSL
        }
    }
}

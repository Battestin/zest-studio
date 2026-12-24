// Os desenhos dos botões, feitos do zero numa grade de 24 x 24 (comandos de caminho do SVG).
// Assim não dependem de fontes nem de imagens, e ficam nítidos em qualquer tamanho de tela.
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include <map>

namespace theme {

struct IconShape {
    const char* name;
    const char* fill;  // partes cheias; onde duas se cruzam, abre um furo
    const char* line;  // partes em linha
    float width;       // espessura da linha
    float turn = 0;    // o desenho todo girado, em graus
};

inline constexpr IconShape kIcons[] = {
    // transporte
    {"play", "M6 3.5l14 8.5-14 8.5z", "", 0},
    {"pause", "M5 4h5v16H5z M14 4h5v16h-5z", "", 0},
    {"stop", "M5 5h14v14H5z", "", 0},
    {"record", "M12 4a8 8 0 1 0 .01 0z", "", 0},
    {"metronome", "M12 6.2a2.3 2.3 0 1 0 .01 0z", "M3 17.5C6 8.5 18 8.5 21 17.5 M12 21V3.5", 1.8f},
    {"looprecord", "M1.5 6.5h10v11h-10z M4 6.5h1.7v6.3H4z M7.4 6.5h1.7v6.3H7.4z M22.9 5.5v5.2h-5.2z M13.2 18.6v-5.2h5.2z",
     "M14.4 10.2a4.3 4.3 0 0 1 6.6-1.4 M21.8 13.8a4.3 4.3 0 0 1-6.6 1.6", 1.6f},
    {"keyboard", "M1.5 6h2.6v3H1.5z M5.1 6h2.6v3H5.1z M8.7 6h2.6v3H8.7z M1.5 10.2h2.6v3H1.5z M5.1 10.2h2.6v3H5.1z M8.7 10.2h2.6v3H8.7z "
                 "M1.5 14.6h9.8V18H1.5z M13 6h9.5v12H13z M15.2 6h1.7v7h-1.7z M18.6 6h1.7v7h-1.7z", "", 0},
    // janelas
    {"browser", "M13 11.7h7v3.4h-7z M13 18h7v3.4h-7z", "M2.5 3.5h4l1.5 2h4.5v5h-10z M6 10.5v9.2h7 M6 13.4h7", 1.5f},
    {"rack", "", "M3 3.5h11v4H3z M3 10h11v4H3z M3 16.5h11v4H3z M17.5 3.5H21v4h-3.5z M17.5 10H21v4h-3.5z M17.5 16.5H21v4h-3.5z", 1.6f},
    {"piano", "M2 4h9.5v16H2z M6 7.6h5.5v2.5H6z M6 13.8h5.5v2.5H6z M13 14.5h4v2.7h-4z M16.6 10.6h4v2.7h-4z M19.6 6.6h3.4v2.7h-3.4z", "", 0},
    {"playlist", "M8.6 1.6h6.8L12 6z M5.5 11.2h6v2.4h-6z M9.4 15h5v2.4h-5z M14 11.2h4.6v2.4H14z", "M3 8h18v13H3z", 1.6f},
    {"mixer", "M3.4 11.4h7.2v5.4H3.4z M5 13.4h4v1.4H5z M13.4 7.4h7.2v5.4h-7.2z M15 9.4h4v1.4h-4z", "M7 2.5v8.9 M7 16.8v4.7 M17 2.5v4.9 M17 12.8v8.7", 1.7f},
    {"follow", "M3 9.4h9.5V4.6L21.5 12l-9 7.4v-4.8H3z", "", 0},
    {"microphone", "M12 1.8a4 4 0 0 1 4 4v6a4 4 0 0 1-8 0v-6a4 4 0 0 1 4-4z", "M5.2 11.2v.8a6.8 6.8 0 0 0 13.6 0v-.8 M12 18.8V22 M8 22h8", 1.6f},
    {"command", "M18.5 2l1.1 2.9 2.9 1.1-2.9 1.1-1.1 2.9-1.1-2.9L14.5 6l2.9-1.1z", "M10 6.2a6 6 0 1 0 .01 0z M14.6 16.6l5.6 5.2", 2.0f},
    // barras das janelas
    {"options", "M8 5l9 7-9 7z", "", 0},
    {"title", "M15.5 7l7 5-7 5z", "M2.5 9.2H7l4.8-4.4v14.4L7 14.8H2.5z", 1.6f},
    {"minimise", "M5 8.4h14v3.2H5z", "", 0},
    {"windowmin", "M4 17h16v4H4z", "", 0},
    {"maximise", "M4 5.5h16v3.6H4z", "M4.8 6.3h14.4v11.4H4.8z", 1.7f},
    {"close", "", "M3.6 3.6l16.8 16.8 M20.4 3.6L3.6 20.4", 1.9f},
    {"cross", "", "M4 4l16 16 M20 4L4 20", 1.9f},
    {"loop", "M8.6 3L2.4 9l6.2 6v-4.2h5.6a3.9 3.9 0 0 1 0 7.8h-3.4v3h3.4a6.9 6.9 0 0 0 0-13.8H8.6z", "", 0},
    {"graph", "M1.4 16.6h2.8v3.4H1.4z M6 11h2.8v9H6z M10.6 4h2.8v16h-2.8z M15.2 11h2.8v9h-2.8z M19.8 6h2.8v14h-2.8z", "", 0},
    {"steps", "M.8 4.4h6.4v15.2H.8z M2.4 6.8h3.2v1.7H2.4z M8.8 4.4h6.4v15.2H8.8z M10.4 6.8h3.2v1.7h-3.2z M16.8 4.4h6.4v15.2h-6.4z M18.4 6.8h3.2v1.7h-3.2z", "", 0},
    {"starter", "M9.2 9.2h6v6h-6z M11.4 11.4h1.6v1.6h-1.6z M12 .8l5 3.2-5 3.2z", "M12 4a8.2 8.2 0 1 0 7.8 5.6", 1.9f},
    {"wrench", "M23 4.6C20.8 1.6 16.8.8 13.6 2.8c-3 1.9-4 5-3.2 8.2L1.9 18c-1.5 1.3-1.6 3.1-.4 4.3 1.2 1.2 3.1 1.1 4.3-.4l7.4-8.6c4 1.4 8.4-.2 10.2-3.9l-4.9.4c-2 .1-3.2-1.2-3.1-2.9.1-1.7 1.4-2.8 3.2-2.7z M11.1 13.1l-7.9 6.7c-.9.8.2 1.9 1 1l6.9-7.7z", "", 0},
    {"magnet", "M2.2 21.8V11C2.2 5.2 6.4 1.6 12 1.6s9.8 3.6 9.8 9.4v10.8h-6.4V11.4c0-2.1-1.3-3.4-3.4-3.4s-3.4 1.3-3.4 3.4v10.4z M3.8 16.2v3.2h1.6v-3.2z M18.6 16.2v3.2h1.6v-3.2z", "", 0},
    {"note", "M13.2 1.6h1.5c.1 4.6 5 5 4.7 10.2-.1 1.8-.8 3.2-1.8 4.3.7-4-1.4-5.8-4-6.3l-1.9 8.8c-.5 2.3-2.8 3.9-5.1 3.7-2.2-.2-3.4-1.8-3-3.7.5-2.1 2.8-3.5 5.1-3.1.5.1.9.2 1.2.4z", "", 0},
    {"stamp", "", "M12 1.7a10.3 10.3 0 1 0 .01 0z M7.8 8.4h8.4 M7.8 12h8.4 M7.8 15.6h8.4", 1.9f},
    // ferramentas
    {"draw", "", "M2.6 9.2V2.6h7.2l11.4 11.6c2 2 2 4.6.3 6.2-1.8 1.7-4.4 1.6-6.2-.3z M2.6 9.2l7.2-6.6 M7.6 7.4l10.6 10.8", 2.0f},
    {"paint", "M.8 9.6l1.9-1.7-.5-2.3 2.6.1.1-2.6 2.3.7L9 1.4l7 6.9-8.2 8.1z M17.1 9.4l1.6 1.6c-.9 1.4-.4 2.8 1.2 4 2.4 1.7 4.4 3.5 2.6 5.9-1.7 2.3-4.2 1.2-5.9-.9-1.3-1.7-2.7-2.3-4.3-1.3l-3.4-1.2z M19.6 18.2a1.1 1.1 0 1 0 .01 0z M2.7 13.2c1.4 2 1.9 4 1.9 6.4-.1 2.4-3.1 2.4-3.2 0-.1-2.4.4-4.4 1.3-6.4z", "", 0},
    {"paintsteps", "M.8 10.4l1.6-1.5-.4-2.1 2.3.1.1-2.3 2.1.6 1.3-1.8 6.4 6.3-7.3 7.2z M15.2 10.8l1.5 1.5c-.8 1.3-.3 2.5 1.1 3.5 2.2 1.6 4 3.2 2.4 5.3-1.6 2.1-3.9 1.1-5.4-.8-1.2-1.5-2.4-2.1-3.9-1.2l-3-1z M17.6 18.6a1 1 0 1 0 .01 0z M2.5 13.8c1.3 1.8 1.7 3.6 1.7 5.7-.1 2.2-2.8 2.2-2.9 0-.1-2.1.4-3.9 1.2-5.7z M18.8 1.2h2v3.2H24v2h-3.2v3.2h-2V6.4h-3.2v-2h3.2z", "", 0},
    {"erase", "", "M12 2.2a9.8 9.8 0 1 0 .01 0z M5.4 18.6L18.6 5.4", 2.3f},
    {"mute", "M1 9.2c0-1.1.7-1.8 1.8-1.8C7 7.4 9.4 4.8 10.8.8h2.4v22.4h-2.4C9.4 19.2 7 16.6 2.8 16.6 1.7 16.6 1 15.9 1 14.8z", "M15.4 7.6l8 8.8 M23.4 7.6l-8 8.8", 2.1f},
    {"slip", "M1.2 12l6-5.6v3.8h9.6V6.4l6 5.6-6 5.6v-3.8H7.2v3.8z", "", 0},
    {"slice", "M.8 2.2h10.6v14.4z M4.4 4l5.4 7.4V4z M13.2 2.2h4.6c3 0 4.8 1.9 4.8 4.8v13.6c0 1.8-1 2.8-2.7 2.8-1.6 0-2.6-.6-3.6-2.1l-3.1-4.6z M17.8 10.8a1.4 1.4 0 1 0 .01 0z", "", 0},
    {"select", "", "M2.4 8.8V6.4c0-2.6 1.4-4 4-4h2.4 M15.2 2.4h2.4c2.6 0 4 1.4 4 4v2.4 M21.6 15.2v2.4c0 2.6-1.4 4-4 4h-2.4 M8.8 21.6H6.4c-2.6 0-4-1.4-4-4v-2.4", 2.4f},
    {"zoom", "M16.2 18.4l2.4-2.4 4.1 3.4c1.2 1 1.4 2.2.6 3.1-.9.9-2.2.8-3.2-.3z M5.2 10.6c0-3.4 2-5.6 5.6-5.6-1.2 1.2-1.2 2.4-2.6 3.4-1.2.8-2.2.8-3 2.2z", "M10.6 1.8a8.9 8.9 0 1 0 .01 0z", 2.3f},
    {"playback", "M1 9.2c0-1.1.7-1.8 1.8-1.8C7 7.4 9.4 4.8 10.8.8h2.4v22.4h-2.4C9.4 19.2 7 16.6 2.8 16.6 1.7 16.6 1 15.9 1 14.8z M16 5h2.3v14H16z M20.6 5h2.3v14h-2.3z", "", 0},
    {"ghost", "M8.6 3.6h5.2v2.9H8.6z M4.6 10.4h5.2v2.9H4.6z M.4 17.2h5.2v2.9H.4z M18.2 3.6H20v2.6h-1.8z M21.2 3.6H23v2.6h-1.8z M14.6 10.4h1.8V13h-1.8z M17.6 10.4h1.8V13h-1.8z M10.8 17.2h1.8v2.6h-1.8z M13.8 17.2h1.8v2.6h-1.8z", "", 0},
    // mixer
    {"touch", "M8 11.4V4.2a1.7 1.7 0 0 1 3.4 0v5.6l.7.1V8.2a1.5 1.5 0 0 1 3 0V10l.7.1v-1a1.4 1.4 0 0 1 2.8 0V15c0 4.2-2.2 7-6.2 7-3.4 0-4.8-1.6-6.4-4.4l-2.6-4.4c-.7-1.4 1-2.5 2.1-1.3z", "", 0},
    {"wave", "M12 2.4c.8 8 2.6 12.4 8.6 13.8H3.4C9.4 14.8 11.2 10.4 12 2.4z M3.4 18.4h17.2v2.4H3.4z", "", 0},
    {"stereo", "M2.4 5.4l8 6.6-8 6.6z M21.6 5.4l-8 6.6 8 6.6z", "", 0},
    {"inspector", "M14.4 4.4h7.2v15.2h-7.2z", "M3.2 5.2h17.6v13.6H3.2z", 1.7f},
    {"clock", "", "M12 3.4a8.6 8.6 0 1 0 .01 0z M12 7.2V12h4.2", 2.0f},
    {"input", "M1.6 9.2h6.2V5l7 7-7 7v-4.2H1.6z", "M13.6 3.8H17a3.6 3.6 0 0 1 3.6 3.6v9.2a3.6 3.6 0 0 1-3.6 3.6h-3.4", 2.0f},
    {"output", "M9.4 9.2h6.2V5l7 7-7 7v-4.2H9.4z", "M10.4 3.8H7a3.6 3.6 0 0 0-3.6 3.6v9.2A3.6 3.6 0 0 0 7 20.2h3.4", 2.0f},
    {"check", "", "M4 12.5l5.5 6L20.5 5", 2.6f},
    {"plug", "M8 1.8h2.4v4.8H8z M13.6 1.8H16v4.8h-2.4z M5.8 7.4h12.4v5.4a6.2 6.2 0 0 1-4.8 6v3.6h-2.8v-3.6a6.2 6.2 0 0 1-4.8-6z", "", 0},
    {"swap", "M10.2 4.6v14.8L3 12z M13.8 4.6v14.8L21 12z", "", 0},
    {"invert", "M4.6 10.2h14.8L12 3z M4.6 13.8h14.8L12 21z", "", 0},
    {"dot", "M12 6.4a5.6 5.6 0 1 0 .01 0z", "", 0},
    {"sendup", "M4 16l8-8 8 8z", "", 0},
    {"senddown", "M8.6 3h6.8v7.4H21L12 21 3 10.4h5.6z", "", 0},
    // janela do canal
    {"sample", "M.2 12l2-.8C3.4 10.6 4 9.6 4.6 7.6c.6 2 1.2 3 2.6 3.4 1.8.2 3-1 4.8-9 1.8 8 3 9.2 4.8 9 1.4-.4 2-1.4 2.6-3.4.6 2 1.2 3 2.4 3.6l2 .8-2 .8c-1.2.6-1.8 1.6-2.4 3.6-.6-2-1.2-3-2.6-3.4-1.8-.2-3 1-4.8 9-1.8-8-3-9.2-4.8-9-1.4.4-2 1.4-2.6 3.4-.6-2-1.2-3-2.4-3.6z", "", 0},
    {"envelope", "", "M4.2 17.4a2.3 2.3 0 1 0 .01 0z M8.6 1.6a2.3 2.3 0 1 0 .01 0z M19.8 17.4a2.3 2.3 0 1 0 .01 0z M4.8 17.4L8 6.2 M9.4 6.2c1.2 6 3.2 9.8 8.2 12.6", 1.5f},
    {"socket", "M1 10.8h3.2V6.6h6.6c3 0 4.8 2.4 4.8 5.4s-1.8 5.4-4.8 5.4H4.2v-4.2H1z M16.6 8.2h6v2.2h-6z M16.6 13.6h6v2.2h-6z", "", 0},
    {"socketgear", "M1 5.4h2V2.6h4.4c2 0 3.2 1.6 3.2 3.6S9.4 9.8 7.4 9.8H3V7H1z M11.2 3.6h4v1.5h-4z M11.2 7.3h4v1.5h-4z",
     "M16 12.4a4 4 0 1 0 .01 0z M16 9.8v2.4 M16 20.4v2.4 M9.6 16.4H12 M20 16.4h2.4 M11.4 11.8l1.8 1.8 M18.8 19.2l1.8 1.8 M20.6 11.8l-1.8 1.8 M13.2 19.2l-1.8 1.8", 1.8f},
    {"gear", "", "M12 6.4a5.6 5.6 0 1 0 .01 0z M12 2v3.6 M12 18.4V22 M2 12h3.6 M18.4 12H22 M4.9 4.9l2.6 2.6 M16.5 16.5l2.6 2.6 M19.1 4.9l-2.6 2.6 M7.5 16.5l-2.6 2.6", 2.4f},
    {"valve", "M12 1.4c3 0 5 2.2 5 5V14H7V6.4c0-2.8 2-5 5-5z M10.8 4.6h2.4V11h-2.4z M5.6 15.2h12.8v2.6H5.6z M8 19h2v3.6H8z M11 19h2v3.6h-2z M14 19h2v3.6h-2z", "", 0},
    {"sine", "", "M2 12.6C4.6 1.6 8.8 1.6 12 12s7.4 10.4 10-.6", 1.6f},
    {"triangle", "", "M1.8 13.2L7.2 5l9.6 14 5.4-8.2", 1.6f},
    {"square", "", "M3.6 19.6V4.6h8.4v15h8.4v-15", 1.6f},
    {"locate", "", "M4 2.4h4.8l1.6 1.6h8v8H4z M12 13.6v8h4 M12 16.8h3.2", 1.6f},
    {"pointer", "M8 11.4V3.2a1.7 1.7 0 0 1 3.4 0v5.6c1.8.2 4.6.6 6 1.4 1.4.8 1.8 2.2 1.6 3.8l-.8 4.4H10c-1-2-3-4.2-4.6-5.8-1-1.2.6-2.8 2.6-1.2z M9.8 19.6h8.8v2.6H9.8z", "", 0, -52},
    {"question", "M10.7 18.4h2.8v2.8h-2.8z", "M6.4 7.4C6.6 1.4 17.6 1.4 17.4 7.8c-.1 3.8-5.3 4-5.3 8.6", 2.3f},
    {"bounce", "M12 2.8l5.4 6.4H6.6z M12 21.2l5.4-6.4H6.6z", "", 0},
    {"sticky", "M12 5l4.6 5.4H7.4z M12 19l4.6-5.4H7.4z M4 .8h16v2H4z M4 21.2h16v2H4z", "", 0},
    {"cycle", "M11 .6v8L16.4 4.6z M13 23.4v-8L7.6 19.4z", "M11.4 4.6a7.6 7.6 0 0 0-5.4 12.4 M12.6 19.4a7.6 7.6 0 0 0 5.4-12.4", 2.0f},
    {"layers", "M9 3.6h13v10h-3.6V8H9z M2 9.4h15v11H2z", "", 0},
    {"onechannel", "", "M12 6a6 6 0 1 0 .01 0z", 1.6f},
    {"twochannels", "M1.6 2.6h5.2v5.2H1.6z M17.2 2.6h5.2v5.2h-5.2z M3.3 4.3h1.8v1.8H3.3z M18.9 4.3h1.8v1.8h-1.8z", "M6.4 4.6h11.2 M4.2 7.4v13h15.6v-13", 1.6f},
    // vários
    {"plus", "M10.2 4h3.6v6.2H20v3.6h-6.2V20h-3.6v-6.2H4v-3.6h6.2z", "", 0},
    {"up", "M4 16.5l8-9 8 9z", "", 0},
    {"down", "M4 7.5l8 9 8-9z", "", 0},
    {"arrowup", "M12 2.6l8 8.6h-5v10H9v-10H4z", "", 0},
    {"undo", "M10.4 2L2 9.2l8.4 7.2v-4.6h2.4c2.6 0 4 1.3 4 3.7 0 1.9-1.4 3.9-3.8 5.7 5.6-.7 9-4 9-8.6 0-4.4-3.2-7-8.4-7h-3.2z", "", 0},
    {"redo", "M13.6 2L22 9.2l-8.4 7.2v-4.6h-2.4c-2.6 0-4 1.3-4 3.7 0 1.9 1.4 3.9 3.8 5.7-5.6-.7-9-4-9-8.6 0-4.4 3.2-7 8.4-7h3.2z", "", 0},
    {"save", "M3 3h14.6L21 6.4V21H3z M7 4.4h8.6v5H7z M6.4 12.6h11.2V21H6.4z M12.6 5.4h1.8v3h-1.8z", "", 0},
    {"export", "M10 2.6h4v8.2h5L12 18 5 10.8h5z M3 19.4h18v2.4H3z", "", 0},
    {"folder", "", "M4 4h6.4l3.2 3.2h8v11.2H4z", 1.6f},
    {"listarrow", "M11 4.9l7.8 7.1-7.8 7.1z", "", 0},
    {"pattern", "M2.4 4h19.2v16H2.4z M6.6 4h3v9h-3z M14.4 4h3v9h-3z M11.6 14.4h.9V20h-.9z", "", 0},
    {"audio", "", "M2.2 12h1.4 M6 8.4v7.2 M9.2 4v16 M12.4 9v6 M15.6 3v18 M18.8 7.6v8.8 M22 11v2", 1.9f},
    {"automation", "M4.6 16a2.8 2.8 0 1 0 .01 0z M19.4 2.4a2.8 2.8 0 1 0 .01 0z", "M6.8 18.6C14 18 10 6 17.2 5.4", 1.8f},
    {"instrument", "M2.4 5h19.2v14H2.4z M7 5h2.6v8H7z M14.4 5H17v8h-2.6z", "", 0},
    {"effect", "", "M12 3a9 9 0 1 0 .01 0z M12 12V5.6", 2.0f},
    {"star", "M12 2.2l3 6.4 7 .9-5.1 4.9 1.3 7L12 18l-6.2 3.4 1.3-7L2 9.5l7-.9z", "", 0},
    {"mouse", "M11.1 4h1.8v6.4h-1.8z", "M12 2.6a5.6 5.6 0 0 1 5.6 5.6v7.6a5.6 5.6 0 0 1-11.2 0V8.2A5.6 5.6 0 0 1 12 2.6z M6.4 10.6h11.2", 1.7f},
    {"chip", "M7 7h10v10H7z", "M9 3v4 M12 3v4 M15 3v4 M9 17v4 M12 17v4 M15 17v4 M3 9h4 M3 12h4 M3 15h4 M17 9h4 M17 12h4 M17 15h4", 1.4f},
    {"voices", "M1.6 12C4.6 7 8.6 5.6 12 7.8 15.4 5.6 19.4 7 22.4 12c-3 5-6.6 6.6-10.4 6.6S4.6 17 1.6 12z M5.4 11.6c4.4 1 8.8 1 13.2 0-4 2.6-9.2 2.6-13.2 0z", "", 0},
    {"eye", "M12 8.6a3.4 3.4 0 1 0 .01 0z", "M2 12c5-7.4 15-7.4 20 0-5 7.4-15 7.4-20 0z", 1.8f},
    {"lock", "M5 10.4h14v10.4H5z", "M8 10.4V7a4 4 0 0 1 8 0v3.4", 2.0f},
};

/** Desenha um ícone dentro de `area`, do tamanho `size` (padrão: 14 pixels). */
inline void drawIcon(juce::Graphics& g, const juce::String& name, juce::Rectangle<float> area, juce::Colour colour, float size = 14.0f) {
    if (name == "precount") { // a contagem: 3.2.1
        g.setColour(colour);
        g.setFont(juce::Font(juce::FontOptions().withPointHeight(area.getHeight() * 0.42f).withStyle("Bold")).withHorizontalScale(0.75f));
        g.drawText("3.2.1", area, juce::Justification::centred, false);
        return;
    }
    struct Paths { juce::Path fill, line; float width = 0; };
    static std::map<juce::String, Paths> cache;
    auto found = cache.find(name);
    if (found == cache.end()) {
        Paths paths;
        for (const auto& shape : kIcons)
            if (name == shape.name) {
                paths.fill = juce::Drawable::parseSVGPath(shape.fill);
                paths.fill.setUsingNonZeroWinding(false);
                paths.line = juce::Drawable::parseSVGPath(shape.line);
                paths.width = shape.width;
                const auto turn = juce::AffineTransform::rotation(juce::degreesToRadians(shape.turn), 12, 12);
                paths.fill.applyTransform(turn);
                paths.line.applyTransform(turn);
            }
        found = cache.emplace(name, std::move(paths)).first;
    }
    const float s = juce::jmin(area.getWidth(), area.getHeight(), size);
    const auto place = juce::AffineTransform::scale(s / 24.0f).translated(area.getCentreX() - s / 2, area.getCentreY() - s / 2);
    g.setColour(colour);
    if (!found->second.fill.isEmpty()) g.fillPath(found->second.fill, place);
    if (!found->second.line.isEmpty())
        g.strokePath(found->second.line, juce::PathStrokeType(found->second.width, juce::PathStrokeType::mitered, juce::PathStrokeType::butt), place);
}

/** A marca do Zest (uma fatia de laranja) em contorno, para o fundo da área de trabalho. */
inline juce::Path zestMark() {
    juce::Path mark;
    mark.setUsingNonZeroWinding(false);
    mark.addEllipse(-182, -182, 364, 364);
    mark.addEllipse(-163, -163, 326, 326);
    for (int i = 0; i < 8; ++i) { // oito gomos: os quatro das pontas são maiores
        const bool big = i % 2 == 0;
        const float outer = big ? 142.0f : 108.0f, inner = 34, half = big ? 0.25f : 0.32f, turn = juce::MathConstants<float>::pi * 0.25f * static_cast<float>(i);
        juce::Path wedge;
        wedge.startNewSubPath(std::sin(-0.12f) * inner, -std::cos(-0.12f) * inner);
        wedge.lineTo(std::sin(-half) * outer, -std::cos(-half) * outer);
        wedge.addCentredArc(0, 0, outer, outer, 0, -half, half);
        wedge.lineTo(std::sin(0.12f) * inner, -std::cos(0.12f) * inner);
        wedge.closeSubPath();
        mark.addPath(wedge, juce::AffineTransform::rotation(turn));
    }
    return mark;
}

} // namespace theme

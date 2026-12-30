#include <juce_audio_utils/juce_audio_utils.h>
using namespace juce;

static const int NP = 7;
static const char* IDS[]   = { "atn","prx","wid","dif","bfe","mix","dist","out" };
static const char* NAMES[] = { "ATN","PRX","WID","DIF","BFE","MIX","DISTANCE","OUTPUT" };
static const float LO[]  = { -24, -6, -100,   0,  0,   0,   0, -24 };
static const float HI[]  = {   0,  6,    0, 100, 12, 100, 100,  24 };
static const float DEF[] = {  -6,  2,  -30,  40,  3, 100,  50,   0 };
static const StringArray CATS { "Vocals","Adlibs","Synths","Drums","Cinematic","FX","User Presets","Favorites" };
static const Colour AMBER (0xffff9a1a), BG (0xff0d0d0f), PANEL (0xff18181b);

struct Preset { String name, cat, desc; float v[NP]; bool factory; };

static std::vector<Preset> factoryPresets()
{
    return {  // nombre, categoría, descripción, {atn,prx,wid,dif,bfe,mix,dist}
     {"Close Studio Vocal","Vocals","Vocal cercana y con presencia",{-2,3,-10,8,1,100,20},true},
     {"Distant Vocal","Vocals","Voz lejana",{-10,-2,-50,55,0,100,75},true},
     {"Intimate Vocal","Vocals",String::fromUTF8("Cálida y muy cerca"),{-1,5,-20,4,2,100,10},true},
     {"Wide Vocal","Vocals",String::fromUTF8("Cercana conservando el estéreo"),{-3,1,0,30,1,80,35},true},
     {"Atmospheric Vocal","Vocals",String::fromUTF8("Espacio de ensueño"),{-7,0,-15,75,1,70,60},true},
     {"Wide Adlibs","Adlibs",String::fromUTF8("Apertura estéreo"),{-5,0,0,35,0,75,40},true},
     {"Distant Adlibs","Adlibs","Adlibs al fondo",{-12,-3,-60,60,0,100,80},true},
     {"Stereo Movement","Adlibs",String::fromUTF8("Espacio dinámico"),{-6,1,-5,45,0,65,55},true},
     {"Dreamy Adlibs","Adlibs","Ambiente suave",{-8,-1,-20,85,1,70,65},true},
     {"Wide Synth","Synths","Sintetizador amplio",{-3,0,0,28,3,70,30},true},
     {"Deep Space","Synths","Profundidad espacial",{-9,-2,-10,90,4,85,70},true},
     {"Distant Synth","Synths","Sintetizador al fondo",{-11,-3,-55,50,1,100,80},true},
     {"3D Movement","Synths","Profundidad media difusa",{-6,1,-25,55,2,80,50},true},
     {"Distant Drums","Drums",String::fromUTF8("Batería lejana"),{-9,-2,-45,35,2,100,70},true},
     {"Big Impact","Drums","Graves contundentes",{-2,3,-10,18,9,100,25},true},
     {"Room Depth","Drums","Profundidad de sala",{-5,0,-25,48,3,55,50},true},
     {"Deep Atmosphere","Cinematic",String::fromUTF8("Atmósfera densa"),{-8,-1,-10,92,6,90,65},true},
     {"Far Away","Cinematic","Muy lejos",{-18,-4,-75,65,0,100,95},true},
     {"Space Dream","Cinematic",String::fromUTF8("Espacio etéreo"),{-10,0,-20,100,3,80,75},true},
     {"Massive Distance","Cinematic","Distancia enorme",{-15,-3,-35,95,8,100,100},true},
     {"Stereo Motion","FX",String::fromUTF8("Efecto estéreo abierto"),{-4,0,0,50,0,60,45},true},
     {"Space Transition","FX",String::fromUTF8("Transición hacia el fondo"),{-14,-2,-40,80,2,100,85},true},
     {"Deep Impact","FX","Golpe grave profundo",{-6,2,-30,60,12,100,55},true}
    };
}

// Presets de usuario y favoritos: archivo compartido por todos los proyectos.
struct Library
{
    File file = File::getSpecialLocation (File::userApplicationDataDirectory)
                    .getChildFile ("ModeTrack/X3D/library.xml");
    std::vector<Preset> all = factoryPresets();
    StringArray favs;

    Library()
    {
        if (auto xml = parseXML (file))
            for (auto* e : xml->getChildIterator())
            {
                if (e->hasTagName ("FAV")) { favs.add (e->getStringAttribute ("name")); continue; }
                Preset p { e->getStringAttribute ("name"), e->getStringAttribute ("cat"),
                           e->getStringAttribute ("desc"), {}, false };
                for (int i = 0; i < NP; ++i)
                    p.v[i] = (float) e->getDoubleAttribute (String ("p_") + IDS[i], DEF[i]);
                all.push_back (p);
            }
    }
    bool save()
    {
        XmlElement xml ("LIBRARY");
        for (auto& f : favs) xml.createNewChildElement ("FAV")->setAttribute ("name", f);
        for (auto& p : all)
            if (! p.factory)
            {
                auto* e = xml.createNewChildElement ("PRESET");
                e->setAttribute ("name", p.name); e->setAttribute ("cat", p.cat);
                e->setAttribute ("desc", p.desc);
                for (int i = 0; i < NP; ++i) e->setAttribute (String ("p_") + IDS[i], p.v[i]);
            }
        return file.getParentDirectory().createDirectory().wasOk() && xml.writeTo (file);
    }
    int find (const String& n) const
    {
        for (int i = 0; i < (int) all.size(); ++i) if (all[(size_t) i].name == n) return i;
        return -1;
    }
};

struct X3D : AudioProcessor
{
    AudioProcessorValueTreeState apvts { *this, nullptr, "X3D", layout() };
    SharedResourcePointer<Library> lib;
    IIRFilter prx[2], bfe[2], air[2];
    Reverb reverb;
    AudioBuffer<float> dry;
    SmoothedValue<float> gain, width, mix, out;
    double sr = 44100;

    X3D() : AudioProcessor (BusesProperties().withInput ("In", AudioChannelSet::stereo())
                                             .withOutput ("Out", AudioChannelSet::stereo())) {}
    static AudioProcessorValueTreeState::ParameterLayout layout()
    {
        AudioProcessorValueTreeState::ParameterLayout l;
        for (int i = 0; i < 8; ++i)
            l.add (std::make_unique<AudioParameterFloat> (ParameterID { IDS[i], 1 }, NAMES[i],
                       NormalisableRange<float> (LO[i], HI[i], 0.1f), DEF[i]));
        return l;
    }
    float get (int i) const { return apvts.getRawParameterValue (IDS[i])->load(); }

    void prepareToPlay (double rate, int block) override
    {
        sr = rate; dry.setSize (2, block); reverb.setSampleRate (rate); reverb.reset();
        for (int c = 0; c < 2; ++c) { prx[c].reset(); bfe[c].reset(); air[c].reset(); }
        for (auto* s : { &gain, &width, &mix, &out }) s->reset (rate, 0.03);
    }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& b) const override
    {
        return b.getMainInputChannelSet() == AudioChannelSet::stereo()
            && b.getMainOutputChannelSet() == AudioChannelSet::stereo();
    }
    void processBlock (AudioBuffer<float>& buf, MidiBuffer&) override
    {
        ScopedNoDenormals nd;
        const int n = buf.getNumSamples();
        dry.setSize (2, n, false, false, true);
        for (int c = 0; c < 2; ++c) dry.copyFrom (c, 0, buf, c, 0, n);

        const float d = get (6) / 100.0f, amt = d * 2.0f;  // 50 % = valores mostrados
        gain.setTargetValue (Decibels::decibelsToGain (get (0) * amt));
        width.setTargetValue (jlimit (0.0f, 1.0f, 1.0f + get (2) / 100.0f * amt));
        mix.setTargetValue (get (5) / 100.0f);
        out.setTargetValue (Decibels::decibelsToGain (get (7)));

        const double cutoff = jmin (sr * 0.45, 20000.0 * std::pow (0.2, (double) d));
        for (int c = 0; c < 2; ++c)
        {
            prx[c].setCoefficients (IIRCoefficients::makeLowShelf (sr, 250.0, 0.7, Decibels::decibelsToGain (get (1))));
            bfe[c].setCoefficients (IIRCoefficients::makeLowShelf (sr, 80.0, 0.7, Decibels::decibelsToGain (get (4))));
            air[c].setCoefficients (IIRCoefficients::makeLowPass (sr, cutoff));
            auto* x = buf.getWritePointer (c);
            prx[c].processSamples (x, n); bfe[c].processSamples (x, n); air[c].processSamples (x, n);
        }
        const float wet = jmin (1.0f, get (3) / 100.0f * amt);
        Reverb::Parameters r;
        r.roomSize = 0.4f + 0.5f * d; r.damping = 0.5f; r.width = 1.0f;
        r.wetLevel = wet * 0.33f; r.dryLevel = (1.0f - wet * 0.5f) * 0.5f;  // JUCE escala dry x2
        reverb.setParameters (r);
        auto* L = buf.getWritePointer (0); auto* R = buf.getWritePointer (1);
        reverb.processStereo (L, R, n);

        for (int i = 0; i < n; ++i)
        {
            const float g = gain.getNextValue(), w = width.getNextValue(),
                        m = mix.getNextValue(), o = out.getNextValue();
            const float mid = 0.5f * (L[i] + R[i]), side = 0.5f * (L[i] - R[i]) * w;
            const float dl = dry.getSample (0, i), dr = dry.getSample (1, i);
            L[i] = (dl + m * ((mid + side) * g - dl)) * o;
            R[i] = (dr + m * ((mid - side) * g - dr)) * o;
        }
    }

    String current() const { return apvts.state.getProperty ("preset", "Default Preset"); }
    void set (int i, float v)
    {
        auto* p = apvts.getParameter (IDS[i]);
        p->beginChangeGesture(); p->setValueNotifyingHost (p->convertTo0to1 (v)); p->endChangeGesture();
    }
    void load (const Preset& p)
    {
        for (int i = 0; i < NP; ++i) set (i, p.v[i]);
        apvts.state.setProperty ("preset", p.name, nullptr);
    }

    void getStateInformation (MemoryBlock& m) override
    {
        if (auto x = apvts.copyState().createXml()) copyXmlToBinary (*x, m);
    }
    void setStateInformation (const void* data, int size) override
    {
        if (auto x = getXmlFromBinary (data, size)) apvts.replaceState (ValueTree::fromXml (*x));
    }
    AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const String getName() const override { return "ModeTrack X3D"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const String getProgramName (int) override { return {}; }
    void changeProgramName (int, const String&) override {}
};

struct Editor : AudioProcessorEditor, ListBoxModel, Timer
{
    X3D& proc; Library& lib;
    LookAndFeel_V4 lf;
    Slider knob[8];
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> att[8];
    TextButton prev { "<" }, next { ">" }, tab { "PRESETS" }, cat[8],
               saveBtn { "+ Guardar" }, dup { "Duplicar" }, del { "Eliminar" }, clear { "X" };
    Label title;
    TextEditor search;
    ListBox list { {}, this };
    std::vector<int> shown;
    int category = 0; String selected; bool presets = false;
    std::unique_ptr<AlertWindow> dialog;

    Editor (X3D& p) : AudioProcessorEditor (p), proc (p), lib (*p.lib)
    {
        lf.setColour (Slider::rotarySliderFillColourId, AMBER);
        lf.setColour (Slider::thumbColourId, AMBER);
        lf.setColour (TextButton::buttonColourId, PANEL);
        lf.setColour (TextButton::buttonOnColourId, AMBER.darker (0.8f));
        lf.setColour (ListBox::backgroundColourId, BG);
        setLookAndFeel (&lf);
        for (int i = 0; i < 8; ++i)
        {
            knob[i].setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
            knob[i].setTextBoxStyle (Slider::TextBoxBelow, false, 80, 18);
            addAndMakeVisible (knob[i]);
            att[i] = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, IDS[i], knob[i]);
        }
        for (auto* c : std::initializer_list<Component*> { &prev,&next,&tab,&title,&saveBtn,&dup,&del,&clear,&search,&list })
            addAndMakeVisible (c);
        for (int i = 0; i < 8; ++i)
        {
            addAndMakeVisible (cat[i]);
            cat[i].onClick = [this, i] { category = i; search.clear(); refresh(); };
        }
        title.setJustificationType (Justification::centred);
        search.setTextToShowWhenEmpty ("Buscar presets...", Colours::grey);
        search.onTextChange = [this] { refresh(); };
        clear.onClick = [this] { search.clear(); refresh(); };
        prev.onClick = [this] { step (-1); };
        next.onClick = [this] { step (1); };
        tab.onClick = [this] { presets = ! presets; refresh(); resized(); };
        saveBtn.onClick = [this] { askSave(); };
        dup.onClick = [this] { duplicate(); };
        del.onClick = [this] { remove(); };
        list.setRowHeight (44);
        selected = proc.current();
        setSize (900, 600);
        refresh(); startTimerHz (8);
    }
    ~Editor() override { dialog.reset(); setLookAndFeel (nullptr); }

    bool inCategory (const Preset& p, int c) const
    {
        if (c == 6) return ! p.factory;
        if (c == 7) return lib.favs.contains (p.name);
        return p.cat == CATS[c];
    }
    void refresh()
    {
        shown.clear();
        const auto q = search.getText().trim();
        for (int i = 0; i < (int) lib.all.size(); ++i)
        {
            auto& p = lib.all[(size_t) i];
            if (q.isEmpty() ? inCategory (p, category)
                            : p.name.containsIgnoreCase (q) || p.cat.containsIgnoreCase (q))
                shown.push_back (i);
        }
        for (int c = 0; c < 8; ++c)
        {
            int count = 0;
            for (auto& p : lib.all) count += inCategory (p, c);
            cat[c].setButtonText (CATS[c] + " (" + String (count) + ")");
            cat[c].setToggleState (c == category, dontSendNotification);
        }
        const int i = lib.find (selected);
        del.setEnabled (i >= 0 && ! lib.all[(size_t) i].factory);
        dup.setEnabled (i >= 0);
        tab.setButtonText (presets ? "VOLVER" : "PRESETS");
        list.updateContent(); repaint();
    }
    void timerCallback() override { title.setText (proc.current(), dontSendNotification); }

    void step (int dir)
    {
        const int n = (int) shown.size();
        if (n == 0) return;
        int at = -1;
        for (int i = 0; i < n; ++i) if (lib.all[(size_t) shown[(size_t) i]].name == proc.current()) at = i;
        at = at < 0 ? (dir > 0 ? 0 : n - 1) : (at + dir + n) % n;
        loadRow (at);
    }
    void loadRow (int row)
    {
        if (! isPositiveAndBelow (row, (int) shown.size())) return;
        auto& p = lib.all[(size_t) shown[(size_t) row]];
        selected = p.name; proc.load (p); timerCallback(); refresh();
    }
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem (int row, Graphics& g, int w, int h, bool) override
    {
        if (! isPositiveAndBelow (row, getNumRows())) return;
        auto& p = lib.all[(size_t) shown[(size_t) row]];
        g.setColour (p.name == selected ? AMBER.darker (0.7f) : PANEL);
        g.fillRoundedRectangle (2.0f, 2.0f, w - 4.0f, h - 4.0f, 5.0f);
        g.setColour (AMBER);
        for (int i = 0; i < 4; ++i) g.fillRect (12 + i * 6, 16 - (i % 2) * 5, 3, 12 + (i % 2) * 10);
        g.drawText (String::charToString (lib.favs.contains (p.name) ? 0x2605 : 0x2606), w - 36, 0, 28, h, Justification::centred);
        g.setColour (Colours::white); g.drawText (p.name, 48, 4, w - 90, 20, Justification::left);
        g.setColour (Colours::grey);  g.drawText (p.cat + " - " + p.desc, 48, 22, w - 90, 18, Justification::left);
    }
    void listBoxItemClicked (int row, const MouseEvent& e) override
    {
        if (! isPositiveAndBelow (row, getNumRows())) return;
        const auto name = lib.all[(size_t) shown[(size_t) row]].name;
        if (e.x > list.getVisibleRowWidth() - 40)
        {
            if (lib.favs.contains (name)) lib.favs.removeString (name); else lib.favs.add (name);
            persist();
        }
        else selected = name;
        refresh();
    }
    void listBoxItemDoubleClicked (int row, const MouseEvent&) override { loadRow (row); }
    void returnKeyPressed (int row) override { loadRow (row); }

    void message (const String& t) { AlertWindow::showAsync (MessageBoxOptions().withTitle ("ModeTrack X3D").withMessage (t).withButton ("OK"), (ModalComponentManager::Callback*) nullptr); }
    void persist() { if (! lib.save()) message ("No se pudo guardar la biblioteca en disco."); }

    void askSave()
    {
        const int i = lib.find (selected);
        const bool own = i >= 0 && ! lib.all[(size_t) i].factory;
        dialog = std::make_unique<AlertWindow> ("Guardar preset", "Un nombre propio existente se sobrescribe.", MessageBoxIconType::NoIcon);
        dialog->addTextEditor ("name", own ? selected : "Mi preset", "Nombre");
        dialog->addTextEditor ("desc", own ? lib.all[(size_t) i].desc : "", String::fromUTF8("Descripción"));
        auto categories = CATS; categories.removeRange (6, 2);
        dialog->addComboBox ("cat", categories, String::fromUTF8("Categoría"));
        if (own) dialog->getComboBoxComponent ("cat")->setSelectedItemIndex (categories.indexOf (lib.all[(size_t) i].cat));
        dialog->addButton ("Guardar", 1); dialog->addButton ("Cancelar", 0);
        dialog->enterModalState (true, ModalCallbackFunction::create (
            [safe = Component::SafePointer<Editor> (this)] (int ok)
            {
                if (safe == nullptr) return;
                auto& ed = *safe; auto& w = *ed.dialog;
                w.setVisible (false);
                const auto name = w.getTextEditorContents ("name").trim();
                if (ok != 1 || name.isEmpty()) return;
                Preset p { name, w.getComboBoxComponent ("cat")->getText(), w.getTextEditorContents ("desc"), {}, false };
                for (int k = 0; k < NP; ++k) p.v[k] = ed.proc.get (k);
                const int at = ed.lib.find (name);
                if (at >= 0 && ed.lib.all[(size_t) at].factory) { ed.message (String::fromUTF8("Ese nombre es de fábrica y está protegido.")); return; }
                if (at >= 0) ed.lib.all[(size_t) at] = p; else ed.lib.all.push_back (p);
                ed.selected = name;
                ed.proc.apvts.state.setProperty ("preset", name, nullptr);
                ed.persist(); ed.refresh();
            }));
    }
    void duplicate()
    {
        const int i = lib.find (selected);
        if (i < 0) return;
        auto p = lib.all[(size_t) i];
        const auto base = p.name + " copia";
        p.name = base; p.factory = false;
        for (int n = 2; lib.find (p.name) >= 0; ++n) p.name = base + " " + String (n);
        lib.all.push_back (p); selected = p.name; persist(); refresh();
    }
    void remove()
    {
        AlertWindow::showAsync (MessageBoxOptions().withTitle ("Eliminar").withMessage (String::fromUTF8("¿Eliminar ") + selected + "?")
                                    .withButton ("Eliminar").withButton ("Cancelar"),
            [safe = Component::SafePointer<Editor> (this), name = selected] (int r)
            {
                if (safe == nullptr || r != 1) return;
                const int i = safe->lib.find (name);
                if (i < 0 || safe->lib.all[(size_t) i].factory) return;
                safe->lib.all.erase (safe->lib.all.begin() + i);
                safe->lib.favs.removeString (name);
                safe->persist(); safe->refresh();
            });
    }

    void resized() override
    {
        tab.setBounds (770, 18, 110, 34);
        prev.setBounds (370, 18, 34, 34); title.setBounds (404, 18, 250, 34); next.setBounds (654, 18, 34, 34);
        for (int i = 0; i < 7; ++i) knob[i].setVisible (! presets);
        for (int i = 0; i < 3; ++i)
        {
            knob[i].setBounds (50, 90 + i * 145, 150, 115);
            knob[3 + i].setBounds (700, 90 + i * 145, 150, 115);
        }
        knob[6].setBounds (375, 390, 150, 120);
        knob[7].setBounds (760, 515, 110, 80);
        for (auto* c : std::initializer_list<Component*> { &search,&list,&saveBtn,&dup,&del,&clear })
            c->setVisible (presets);
        for (int i = 0; i < 8; ++i) { cat[i].setVisible (presets); cat[i].setBounds (20, 85 + i * 42, 170, 36); }
        saveBtn.setBounds (20, 430, 170, 32); dup.setBounds (20, 468, 82, 32); del.setBounds (108, 468, 82, 32);
        search.setBounds (205, 85, 400, 32); clear.setBounds (610, 85, 32, 32);
        list.setBounds (205, 125, 437, 375);
    }
    void paint (Graphics& g) override
    {
        g.fillAll (BG);
        g.setColour (AMBER); g.setFont (28.0f);
        g.drawText ("ModeTrack X3D", 24, 14, 320, 40, Justification::left);
        g.drawRoundedRectangle (8.0f, 72.0f, 884.0f, 440.0f, 12.0f, 1.5f);
        g.setFont (15.0f); g.drawText ("OUTPUT", 690, 540, 70, 20, Justification::left);
        if (! presets)
        {
            const float d = proc.get (6) / 100.0f;
            for (int k = 0; k < 5; ++k) g.drawEllipse (450.0f - 130 + k * 26, 100.0f, 260.0f - k * 52, 260.0f, 0.6f);
            g.drawEllipse (300.0f, 200.0f, 300.0f, 60.0f, 1.0f);
            const float r = 16.0f - 10.0f * d;
            g.fillEllipse (450 - r, 230 - 70 * d - r, 2 * r, 2 * r);
            g.setColour (Colours::white);
            for (int i = 0; i < 6; ++i)
                g.drawText (NAMES[i], knob[i].getX(), knob[i].getY() - 18, 150, 18, Justification::centred);
            g.drawText ("DISTANCE", 375, 370, 150, 18, Justification::centred);
            return;
        }
        if (shown.empty()) { g.setColour (Colours::grey); g.drawText ("No hay resultados", list.getBounds().translated (0, 60).withHeight (30), Justification::centred); }
        const int i = lib.find (selected);
        if (i < 0) return;
        auto& p = lib.all[(size_t) i];
        String engines, values;
        for (int k = 0; k < NP; ++k)
        {
            values << NAMES[k] << ": " << String (p.v[k], 1) << (k == 0 || k == 1 || k == 4 ? " dB\n" : " %\n");
            if (k < 5 && std::abs (p.v[k]) > 0.05f) engines << NAMES[k] << " ";
        }
        g.setFont (22.0f); g.drawFittedText (p.name, 660, 90, 215, 60, Justification::centred, 2);
        g.setFont (14.0f); g.setColour (Colours::white);
        g.drawFittedText (p.cat + "\n" + p.desc + "\n\nMotores: " + engines, 665, 160, 210, 120, Justification::topLeft, 7);
        g.drawFittedText (values, 665, 300, 210, 160, Justification::topLeft, 8);
        g.setColour (Colours::grey); g.drawText ("Doble clic o Enter para cargar", 205, 505, 437, 18, Justification::centred);
    }
    // La esfera sigue a DISTANCE, también bajo automatización.
    float lastDist = -1;
    VBlankAttachment vblank { this, [this] { if (! presets && proc.get (6) != lastDist) { lastDist = proc.get (6); repaint(); } } };
};

AudioProcessorEditor* X3D::createEditor() { return new Editor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new X3D(); }

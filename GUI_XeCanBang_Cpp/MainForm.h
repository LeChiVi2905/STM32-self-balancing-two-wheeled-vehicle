#pragma once

namespace GUIXeCanBangCpp {

    using namespace System;
    using namespace System::ComponentModel;
    using namespace System::Collections;
    using namespace System::Windows::Forms;
    using namespace System::Data;
    using namespace System::Drawing;
    using namespace System::IO::Ports;
    using namespace System::Windows::Forms::DataVisualization::Charting;

    public ref class MainForm : public System::Windows::Forms::Form
    {
    public:
        MainForm(void)
        {
            InitializeComponent();
            curX = 0.0f;
            curTheta = 0.0f;
            curU = 0.0f;
            curXRef = 0.0f;
            curThetaRef = 0.0f;
            timeStep = 0;
            MAX_POINTS = 250;
            hasTelemetry = false;
            xRefSynced = false;
            needLogOn = false;
            connectTicks = 0;
            rxBuffer = L"";
            rxLock = gcnew System::Object();
            trimRefBuf = gcnew cli::array<int>(TRIM_WINDOW);
            trimXBuf = gcnew cli::array<int>(TRIM_WINDOW);
            trimDutyBuf = gcnew cli::array<int>(TRIM_WINDOW);
            trimArmed = false;
            lastTelemetryTick = 0;
            fwReportsXRef = false;
            fwArmed = false;
            trimTextDirty = false;
            driveDir = 0;
            driveTicks = 0;
            autoTrimPending = false;
            ResetTrimWindow();
            trimKnown = false;
            trimCurrent = 0;
        }

    protected:
        ~MainForm()
        {
            if (components)
            {
                delete components;
            }
        }

    private:
        float curX;
        float curTheta;
        float curU;
        float curXRef;
        float curThetaRef;
        int timeStep;
        int MAX_POINTS;
        bool hasTelemetry;
        bool xRefSynced;
        bool needLogOn;
        int connectTicks;
        String^ rxBuffer;
        System::Object^ rxLock;

        // Goi y trim: trung binh goc dat (ref_mrad) khi xe dung yen.
        // Voi Fuzzy PD thuan, luc xe dung yen goc dat = goc can bang that,
        // nen dat trim bang gia tri nay thi het lech vi tri.
        literal int TRIM_WINDOW = 150;      // 150 mau log x 20 ms = 3 s
        literal int TRIM_MAX_X_SPAN = 20;   // mm: x dao dong it hon muc nay moi coi la dung yen
        literal int TRIM_MAX_STEP = 20;     // mrad: firmware chi cho doi trim 20 mrad moi lan khi armed
        cli::array<int>^ trimRefBuf;
        cli::array<int>^ trimXBuf;
        cli::array<int>^ trimDutyBuf;
        int lastTelemetryTick;   // Environment::TickCount luc nhan dong L gan nhat
        bool trimArmed;
        bool fwReportsXRef;   // firmware moi gui xref_mm + armed trong dong L
        bool fwArmed;
        bool trimTextDirty;   // can cap nhat o Trim theo firmware   // xe dang ARM (duty khac 0 trong cua so)
        int trimCount;
        int trimHead;
        bool trimSuggestValid;
        int trimSuggest;
        int trimXSpan;
        bool trimKnown;
        int trimCurrent;

        // GroupBoxes ben phai (chua do thi mau xam, co o luoi)
        System::Windows::Forms::GroupBox^ grpChartPos;
        System::Windows::Forms::GroupBox^ grpChartAngle;
        System::Windows::Forms::GroupBox^ grpChartControl;
        System::Windows::Forms::DataVisualization::Charting::Chart^ chartPosition;
        System::Windows::Forms::DataVisualization::Charting::Chart^ chartAngle;
        System::Windows::Forms::DataVisualization::Charting::Chart^ chartControl;

        // GroupBoxes ben trai (theo anh mau)
        // 1. Serial Communication
        System::Windows::Forms::GroupBox^ grpConnection;
        System::Windows::Forms::Label^ lblPort;
        System::Windows::Forms::ComboBox^ cboPort;
        System::Windows::Forms::Label^ lblBaud;
        System::Windows::Forms::ComboBox^ cboBaud;
        System::Windows::Forms::Button^ btnScan;
        System::Windows::Forms::Button^ btnConnect;
        System::Windows::Forms::Label^ lblStatusSerial;

        // 2. Receive Data
        System::Windows::Forms::GroupBox^ grpReceive;
        System::Windows::Forms::TextBox^ txtReceive;

        // 3. Motor 1 - PID Tuning -> Fuzzy Vi Tri - Tuning
        System::Windows::Forms::GroupBox^ grpPosFuzzy;
        System::Windows::Forms::Label^ lblKePos;
        System::Windows::Forms::TextBox^ txtKePos;
        System::Windows::Forms::Label^ lblKdePos;
        System::Windows::Forms::TextBox^ txtKdePos;
        System::Windows::Forms::Label^ lblKuPos;
        System::Windows::Forms::TextBox^ txtKuPos;
        System::Windows::Forms::Button^ btnSendPtune;
        System::Windows::Forms::Button^ btnDefaultPtune;
        System::Windows::Forms::Button^ btnGetPtune;
        System::Windows::Forms::Label^ lblPosStatus;

        // 4. Motor 1 - Velocity Setting -> Cai Dat Vi Tri (x_ref)
        System::Windows::Forms::GroupBox^ grpPosSetting;
        System::Windows::Forms::Label^ lblXRef;
        System::Windows::Forms::TextBox^ txtXRef;
        System::Windows::Forms::Label^ lblUnitX;
        System::Windows::Forms::Label^ lblCurX;
        System::Windows::Forms::Button^ btnSendSetting;
        System::Windows::Forms::Button^ btnRun;
        System::Windows::Forms::Button^ btnStop;
        System::Windows::Forms::Button^ btnHome;
        System::Windows::Forms::Label^ lblPosSetStatus;

        // 5. Motor 2 - PID Tuning -> Fuzzy Can Bang - Tuning
        System::Windows::Forms::GroupBox^ grpBalFuzzy;
        System::Windows::Forms::Label^ lblKeBal;
        System::Windows::Forms::TextBox^ txtKeBal;
        System::Windows::Forms::Label^ lblKdeBal;
        System::Windows::Forms::TextBox^ txtKdeBal;
        System::Windows::Forms::Label^ lblMaxDuty;
        System::Windows::Forms::TextBox^ txtMaxDuty;
        System::Windows::Forms::Label^ lblDeadband;
        System::Windows::Forms::TextBox^ txtDeadband;
        System::Windows::Forms::Button^ btnSendTune;
        System::Windows::Forms::Button^ btnDefaultTune;
        System::Windows::Forms::Button^ btnGetTune;
        System::Windows::Forms::Label^ lblBalStatus;
        System::Windows::Forms::Label^ lblBalInfo;

        // 6. Lenh Dieu Khien He Thong
        System::Windows::Forms::GroupBox^ grpSystem;
        System::Windows::Forms::Button^ btnArm;
        System::Windows::Forms::Button^ btnDisarm;
        System::Windows::Forms::Button^ btnCal;
        System::Windows::Forms::Button^ btnResetChart;
        System::Windows::Forms::Label^ lblTrim;
        System::Windows::Forms::TextBox^ txtTrim;
        System::Windows::Forms::Button^ btnSendTrim;
        System::Windows::Forms::Button^ btnAutoTrim;
        System::Windows::Forms::Label^ lblTrimHint;
        System::Windows::Forms::Label^ lblSysNotice;
        System::Windows::Forms::CheckBox^ chkAutoTrim;

        // 7. Lai xe bang tay (giu nut / phim W A S D)
        System::Windows::Forms::GroupBox^ grpDrive;
        System::Windows::Forms::Label^ lblDriveSpeed;
        System::Windows::Forms::TextBox^ txtDriveSpeed;
        System::Windows::Forms::Label^ lblDriveTurn;
        System::Windows::Forms::TextBox^ txtDriveTurn;
        System::Windows::Forms::Button^ btnFwd;
        System::Windows::Forms::Button^ btnBack;
        System::Windows::Forms::Button^ btnLeft;
        System::Windows::Forms::Button^ btnRight;
        System::Windows::Forms::Label^ lblDriveHint;
        int driveDir;     // 0 dung, 1 toi, 2 lui, 3 trai, 4 phai
        bool autoTrimPending;   // can hieu chinh trim sau lan ARM nay
        int driveTicks;

        System::IO::Ports::SerialPort^ serialPort1;
        System::Windows::Forms::Timer^ timerChart;
        System::ComponentModel::IContainer^ components;

        void InitializeComponent(void)
        {
            this->components = (gcnew System::ComponentModel::Container());

            // Khoi tao cac controls
            this->grpConnection = (gcnew System::Windows::Forms::GroupBox());
            this->lblPort = (gcnew System::Windows::Forms::Label());
            this->cboPort = (gcnew System::Windows::Forms::ComboBox());
            this->lblBaud = (gcnew System::Windows::Forms::Label());
            this->cboBaud = (gcnew System::Windows::Forms::ComboBox());
            this->btnScan = (gcnew System::Windows::Forms::Button());
            this->btnConnect = (gcnew System::Windows::Forms::Button());
            this->lblStatusSerial = (gcnew System::Windows::Forms::Label());

            this->grpReceive = (gcnew System::Windows::Forms::GroupBox());
            this->txtReceive = (gcnew System::Windows::Forms::TextBox());

            this->grpPosFuzzy = (gcnew System::Windows::Forms::GroupBox());
            this->lblKePos = (gcnew System::Windows::Forms::Label());
            this->txtKePos = (gcnew System::Windows::Forms::TextBox());
            this->lblKdePos = (gcnew System::Windows::Forms::Label());
            this->txtKdePos = (gcnew System::Windows::Forms::TextBox());
            this->lblKuPos = (gcnew System::Windows::Forms::Label());
            this->txtKuPos = (gcnew System::Windows::Forms::TextBox());
            this->btnSendPtune = (gcnew System::Windows::Forms::Button());
            this->btnDefaultPtune = (gcnew System::Windows::Forms::Button());
            this->btnGetPtune = (gcnew System::Windows::Forms::Button());
            this->lblPosStatus = (gcnew System::Windows::Forms::Label());

            this->grpPosSetting = (gcnew System::Windows::Forms::GroupBox());
            this->lblXRef = (gcnew System::Windows::Forms::Label());
            this->txtXRef = (gcnew System::Windows::Forms::TextBox());
            this->lblUnitX = (gcnew System::Windows::Forms::Label());
            this->lblCurX = (gcnew System::Windows::Forms::Label());
            this->btnSendSetting = (gcnew System::Windows::Forms::Button());
            this->btnRun = (gcnew System::Windows::Forms::Button());
            this->btnStop = (gcnew System::Windows::Forms::Button());
            this->btnHome = (gcnew System::Windows::Forms::Button());
            this->lblPosSetStatus = (gcnew System::Windows::Forms::Label());

            this->grpBalFuzzy = (gcnew System::Windows::Forms::GroupBox());
            this->lblKeBal = (gcnew System::Windows::Forms::Label());
            this->txtKeBal = (gcnew System::Windows::Forms::TextBox());
            this->lblKdeBal = (gcnew System::Windows::Forms::Label());
            this->txtKdeBal = (gcnew System::Windows::Forms::TextBox());
            this->lblMaxDuty = (gcnew System::Windows::Forms::Label());
            this->txtMaxDuty = (gcnew System::Windows::Forms::TextBox());
            this->lblDeadband = (gcnew System::Windows::Forms::Label());
            this->txtDeadband = (gcnew System::Windows::Forms::TextBox());
            this->btnSendTune = (gcnew System::Windows::Forms::Button());
            this->btnDefaultTune = (gcnew System::Windows::Forms::Button());
            this->btnGetTune = (gcnew System::Windows::Forms::Button());
            this->lblBalStatus = (gcnew System::Windows::Forms::Label());
            this->lblBalInfo = (gcnew System::Windows::Forms::Label());

            this->grpSystem = (gcnew System::Windows::Forms::GroupBox());
            this->btnArm = (gcnew System::Windows::Forms::Button());
            this->btnDisarm = (gcnew System::Windows::Forms::Button());
            this->btnCal = (gcnew System::Windows::Forms::Button());
            this->btnResetChart = (gcnew System::Windows::Forms::Button());
            this->lblTrim = (gcnew System::Windows::Forms::Label());
            this->txtTrim = (gcnew System::Windows::Forms::TextBox());
            this->btnSendTrim = (gcnew System::Windows::Forms::Button());
            this->btnAutoTrim = (gcnew System::Windows::Forms::Button());
            this->lblTrimHint = (gcnew System::Windows::Forms::Label());
            this->lblSysNotice = (gcnew System::Windows::Forms::Label());
            this->chkAutoTrim = (gcnew System::Windows::Forms::CheckBox());

            this->grpChartPos = (gcnew System::Windows::Forms::GroupBox());
            this->grpChartAngle = (gcnew System::Windows::Forms::GroupBox());
            this->grpChartControl = (gcnew System::Windows::Forms::GroupBox());
            this->chartPosition = (gcnew System::Windows::Forms::DataVisualization::Charting::Chart());
            this->chartAngle = (gcnew System::Windows::Forms::DataVisualization::Charting::Chart());
            this->chartControl = (gcnew System::Windows::Forms::DataVisualization::Charting::Chart());

            this->grpDrive = (gcnew System::Windows::Forms::GroupBox());
            this->lblDriveSpeed = (gcnew System::Windows::Forms::Label());
            this->txtDriveSpeed = (gcnew System::Windows::Forms::TextBox());
            this->lblDriveTurn = (gcnew System::Windows::Forms::Label());
            this->txtDriveTurn = (gcnew System::Windows::Forms::TextBox());
            this->btnFwd = (gcnew System::Windows::Forms::Button());
            this->btnBack = (gcnew System::Windows::Forms::Button());
            this->btnLeft = (gcnew System::Windows::Forms::Button());
            this->btnRight = (gcnew System::Windows::Forms::Button());
            this->lblDriveHint = (gcnew System::Windows::Forms::Label());

            this->serialPort1 = (gcnew System::IO::Ports::SerialPort(this->components));
            this->timerChart = (gcnew System::Windows::Forms::Timer(this->components));

            // ==========================================
            // 1. GroupBox Serial Communication
            // ==========================================
            this->grpConnection->Controls->Add(this->lblPort);
            this->grpConnection->Controls->Add(this->cboPort);
            this->grpConnection->Controls->Add(this->lblBaud);
            this->grpConnection->Controls->Add(this->cboBaud);
            this->grpConnection->Controls->Add(this->btnScan);
            this->grpConnection->Controls->Add(this->btnConnect);
            this->grpConnection->Controls->Add(this->lblStatusSerial);
            this->grpConnection->Font = (gcnew System::Drawing::Font(L"Segoe UI", 9, System::Drawing::FontStyle::Regular));
            this->grpConnection->Location = System::Drawing::Point(12, 10);
            this->grpConnection->Name = L"grpConnection";
            this->grpConnection->Size = System::Drawing::Size(360, 80);
            this->grpConnection->TabIndex = 0;
            this->grpConnection->TabStop = false;
            this->grpConnection->Text = L"Serial Communication";

            this->lblPort->AutoSize = true;
            this->lblPort->Location = System::Drawing::Point(10, 22);
            this->lblPort->Name = L"lblPort";
            this->lblPort->Size = System::Drawing::Size(32, 15);
            this->lblPort->Text = L"Port:";

            this->cboPort->FormattingEnabled = true;
            this->cboPort->Location = System::Drawing::Point(46, 19);
            this->cboPort->Name = L"cboPort";
            this->cboPort->Size = System::Drawing::Size(102, 23);

            this->lblBaud->AutoSize = true;
            this->lblBaud->Location = System::Drawing::Point(155, 22);
            this->lblBaud->Name = L"lblBaud";
            this->lblBaud->Size = System::Drawing::Size(37, 15);
            this->lblBaud->Text = L"Baud:";

            this->cboBaud->FormattingEnabled = true;
            this->cboBaud->Items->AddRange(gcnew cli::array<System::Object^>(3) { L"115200", L"921600", L"2000000" });
            this->cboBaud->Location = System::Drawing::Point(195, 19);
            this->cboBaud->Name = L"cboBaud";
            this->cboBaud->Size = System::Drawing::Size(95, 23);

            this->btnScan->Location = System::Drawing::Point(296, 18);
            this->btnScan->Name = L"btnScan";
            this->btnScan->Size = System::Drawing::Size(54, 25);
            this->btnScan->Text = L"Quet";
            this->btnScan->UseVisualStyleBackColor = true;
            this->btnScan->Click += gcnew System::EventHandler(this, &MainForm::btnScan_Click);

            this->btnConnect->Location = System::Drawing::Point(10, 48);
            this->btnConnect->Name = L"btnConnect";
            this->btnConnect->Size = System::Drawing::Size(95, 25);
            this->btnConnect->Text = L"Open Port";
            this->btnConnect->UseVisualStyleBackColor = true;
            this->btnConnect->Click += gcnew System::EventHandler(this, &MainForm::btnConnect_Click);

            this->lblStatusSerial->AutoSize = true;
            this->lblStatusSerial->Location = System::Drawing::Point(115, 53);
            this->lblStatusSerial->Name = L"lblStatusSerial";
            this->lblStatusSerial->Size = System::Drawing::Size(120, 15);
            this->lblStatusSerial->Text = L"Status: Disconnected";

            // ==========================================
            // 2. GroupBox Receive Data
            // ==========================================
            this->grpReceive->Controls->Add(this->txtReceive);
            this->grpReceive->Font = (gcnew System::Drawing::Font(L"Segoe UI", 9, System::Drawing::FontStyle::Regular));
            this->grpReceive->Location = System::Drawing::Point(12, 95);
            this->grpReceive->Name = L"grpReceive";
            this->grpReceive->Size = System::Drawing::Size(360, 125);
            this->grpReceive->TabIndex = 1;
            this->grpReceive->TabStop = false;
            this->grpReceive->Text = L"Receive Data";

            this->txtReceive->BackColor = System::Drawing::Color::White;
            this->txtReceive->Font = (gcnew System::Drawing::Font(L"Consolas", 8.25F));
            this->txtReceive->Location = System::Drawing::Point(10, 19);
            this->txtReceive->Multiline = true;
            this->txtReceive->Name = L"txtReceive";
            this->txtReceive->ReadOnly = true;
            this->txtReceive->ScrollBars = System::Windows::Forms::ScrollBars::Vertical;
            this->txtReceive->Size = System::Drawing::Size(340, 96);

            // ==========================================
            // 3. GroupBox Fuzzy Vi Tri - Tuning
            // ==========================================
            this->grpPosFuzzy->Controls->Add(this->lblKePos);
            this->grpPosFuzzy->Controls->Add(this->txtKePos);
            this->grpPosFuzzy->Controls->Add(this->lblKdePos);
            this->grpPosFuzzy->Controls->Add(this->txtKdePos);
            this->grpPosFuzzy->Controls->Add(this->lblKuPos);
            this->grpPosFuzzy->Controls->Add(this->txtKuPos);
            this->grpPosFuzzy->Controls->Add(this->btnSendPtune);
            this->grpPosFuzzy->Controls->Add(this->btnDefaultPtune);
            this->grpPosFuzzy->Controls->Add(this->btnGetPtune);
            this->grpPosFuzzy->Controls->Add(this->lblPosStatus);
            this->grpPosFuzzy->Font = (gcnew System::Drawing::Font(L"Segoe UI", 9, System::Drawing::FontStyle::Regular));
            this->grpPosFuzzy->Location = System::Drawing::Point(12, 225);
            this->grpPosFuzzy->Name = L"grpPosFuzzy";
            this->grpPosFuzzy->Size = System::Drawing::Size(360, 115);
            this->grpPosFuzzy->TabIndex = 2;
            this->grpPosFuzzy->TabStop = false;
            this->grpPosFuzzy->Text = L"Fuzzy Vi Tri - Tuning";

            this->lblKePos->AutoSize = true;
            this->lblKePos->Location = System::Drawing::Point(10, 23);
            this->lblKePos->Text = L"Ke:";

            this->txtKePos->Location = System::Drawing::Point(35, 20);
            this->txtKePos->Size = System::Drawing::Size(60, 23);
            this->txtKePos->Text = L"8.0";

            this->lblKdePos->AutoSize = true;
            this->lblKdePos->Location = System::Drawing::Point(105, 23);
            this->lblKdePos->Text = L"Kde:";

            this->txtKdePos->Location = System::Drawing::Point(140, 20);
            this->txtKdePos->Size = System::Drawing::Size(60, 23);
            this->txtKdePos->Text = L"6.0";

            this->lblKuPos->AutoSize = true;
            this->lblKuPos->Location = System::Drawing::Point(215, 23);
            this->lblKuPos->Text = L"Ku:";

            this->txtKuPos->Location = System::Drawing::Point(245, 20);
            this->txtKuPos->Size = System::Drawing::Size(60, 23);
            this->txtKuPos->Text = L"60";

            this->btnSendPtune->Location = System::Drawing::Point(10, 50);
            this->btnSendPtune->Size = System::Drawing::Size(85, 26);
            this->btnSendPtune->Text = L"SEND";
            this->btnSendPtune->UseVisualStyleBackColor = true;
            this->btnSendPtune->Click += gcnew System::EventHandler(this, &MainForm::btnSendPtune_Click);

            this->btnDefaultPtune->Location = System::Drawing::Point(105, 50);
            this->btnDefaultPtune->Size = System::Drawing::Size(85, 26);
            this->btnDefaultPtune->Text = L"TUNING";
            this->btnDefaultPtune->UseVisualStyleBackColor = true;
            this->btnDefaultPtune->Click += gcnew System::EventHandler(this, &MainForm::btnDefaultPtune_Click);

            this->btnGetPtune->Location = System::Drawing::Point(200, 50);
            this->btnGetPtune->Size = System::Drawing::Size(85, 26);
            this->btnGetPtune->Text = L"GET DATA";
            this->btnGetPtune->UseVisualStyleBackColor = true;
            this->btnGetPtune->Click += gcnew System::EventHandler(this, &MainForm::btnGetPtune_Click);

            this->lblPosStatus->AutoSize = true;
            this->lblPosStatus->Location = System::Drawing::Point(10, 85);
            this->lblPosStatus->Text = L"Fuzzy Vi Tri Status: San sang";

            // ==========================================
            // 4. GroupBox Cai Dat Vi Tri (x_ref)
            // ==========================================
            this->grpPosSetting->Controls->Add(this->lblXRef);
            this->grpPosSetting->Controls->Add(this->txtXRef);
            this->grpPosSetting->Controls->Add(this->lblUnitX);
            this->grpPosSetting->Controls->Add(this->btnSendSetting);
            this->grpPosSetting->Controls->Add(this->lblCurX);
            this->grpPosSetting->Controls->Add(this->btnRun);
            this->grpPosSetting->Controls->Add(this->btnStop);
            this->grpPosSetting->Controls->Add(this->btnHome);
            this->grpPosSetting->Controls->Add(this->lblPosSetStatus);
            this->grpPosSetting->Font = (gcnew System::Drawing::Font(L"Segoe UI", 9, System::Drawing::FontStyle::Regular));
            this->grpPosSetting->Location = System::Drawing::Point(12, 345);
            this->grpPosSetting->Name = L"grpPosSetting";
            this->grpPosSetting->Size = System::Drawing::Size(360, 115);
            this->grpPosSetting->TabIndex = 3;
            this->grpPosSetting->TabStop = false;
            this->grpPosSetting->Text = L"Cai Dat Vi Tri (x_ref)";

            this->lblXRef->AutoSize = true;
            this->lblXRef->Location = System::Drawing::Point(10, 23);
            this->lblXRef->Text = L"x_ref:";

            this->txtXRef->Location = System::Drawing::Point(55, 20);
            this->txtXRef->Size = System::Drawing::Size(70, 23);
            this->txtXRef->Text = L"0";

            this->lblUnitX->AutoSize = true;
            this->lblUnitX->Location = System::Drawing::Point(130, 23);
            this->lblUnitX->Text = L"mm";

            this->btnSendSetting->Location = System::Drawing::Point(185, 18);
            this->btnSendSetting->Size = System::Drawing::Size(165, 26);
            this->btnSendSetting->Text = L"SENDSETTING";
            this->btnSendSetting->UseVisualStyleBackColor = true;
            this->btnSendSetting->Click += gcnew System::EventHandler(this, &MainForm::btnSendSetting_Click);

            this->lblCurX->AutoSize = true;
            this->lblCurX->Location = System::Drawing::Point(10, 55);
            this->lblCurX->Text = L"x hien tai: 0.000 m";

            this->btnRun->Location = System::Drawing::Point(185, 48);
            this->btnRun->Size = System::Drawing::Size(52, 26);
            this->btnRun->Text = L"RUN";
            this->btnRun->UseVisualStyleBackColor = true;
            this->btnRun->Click += gcnew System::EventHandler(this, &MainForm::btnRun_Click);

            this->btnStop->Location = System::Drawing::Point(241, 48);
            this->btnStop->Size = System::Drawing::Size(52, 26);
            this->btnStop->Text = L"STOP";
            this->btnStop->UseVisualStyleBackColor = true;
            this->btnStop->Click += gcnew System::EventHandler(this, &MainForm::btnStop_Click);

            // Nut HOME: dua xe ve dung cho luc bam ARM (x = 0)
            this->btnHome->Location = System::Drawing::Point(297, 48);
            this->btnHome->Size = System::Drawing::Size(53, 26);
            this->btnHome->Text = L"HOME";
            this->btnHome->Font = (gcnew System::Drawing::Font(L"Segoe UI", 9, System::Drawing::FontStyle::Bold));
            this->btnHome->UseVisualStyleBackColor = true;
            this->btnHome->Click += gcnew System::EventHandler(this, &MainForm::btnHome_Click);

            this->lblPosSetStatus->AutoSize = true;
            this->lblPosSetStatus->Location = System::Drawing::Point(10, 87);
            this->lblPosSetStatus->Text = L"Vi Tri Status: San sang";

            // ==========================================
            // 5. GroupBox Fuzzy Can Bang - Tuning
            // ==========================================
            this->grpBalFuzzy->Controls->Add(this->lblKeBal);
            this->grpBalFuzzy->Controls->Add(this->txtKeBal);
            this->grpBalFuzzy->Controls->Add(this->lblKdeBal);
            this->grpBalFuzzy->Controls->Add(this->txtKdeBal);
            this->grpBalFuzzy->Controls->Add(this->lblMaxDuty);
            this->grpBalFuzzy->Controls->Add(this->txtMaxDuty);
            this->grpBalFuzzy->Controls->Add(this->lblDeadband);
            this->grpBalFuzzy->Controls->Add(this->txtDeadband);
            this->grpBalFuzzy->Controls->Add(this->btnSendTune);
            this->grpBalFuzzy->Controls->Add(this->btnDefaultTune);
            this->grpBalFuzzy->Controls->Add(this->btnGetTune);
            this->grpBalFuzzy->Controls->Add(this->lblBalStatus);
            this->grpBalFuzzy->Controls->Add(this->lblBalInfo);
            this->grpBalFuzzy->Font = (gcnew System::Drawing::Font(L"Segoe UI", 9, System::Drawing::FontStyle::Regular));
            this->grpBalFuzzy->Location = System::Drawing::Point(12, 465);
            this->grpBalFuzzy->Name = L"grpBalFuzzy";
            this->grpBalFuzzy->Size = System::Drawing::Size(360, 135);
            this->grpBalFuzzy->TabIndex = 4;
            this->grpBalFuzzy->TabStop = false;
            this->grpBalFuzzy->Text = L"Fuzzy Can Bang - Tuning";

            this->lblKeBal->AutoSize = true;
            this->lblKeBal->Location = System::Drawing::Point(8, 22);
            this->lblKeBal->Text = L"Ke:";

            this->txtKeBal->Location = System::Drawing::Point(32, 19);
            this->txtKeBal->Size = System::Drawing::Size(50, 23);
            this->txtKeBal->Text = L"8.0";

            this->lblKdeBal->AutoSize = true;
            this->lblKdeBal->Location = System::Drawing::Point(88, 22);
            this->lblKdeBal->Text = L"Kde:";

            this->txtKdeBal->Location = System::Drawing::Point(118, 19);
            this->txtKdeBal->Size = System::Drawing::Size(50, 23);
            this->txtKdeBal->Text = L"0.6";

            this->lblMaxDuty->AutoSize = true;
            this->lblMaxDuty->Location = System::Drawing::Point(173, 22);
            this->lblMaxDuty->Text = L"MaxDuty:";

            this->txtMaxDuty->Location = System::Drawing::Point(232, 19);
            this->txtMaxDuty->Size = System::Drawing::Size(45, 23);
            this->txtMaxDuty->Text = L"650";

            this->lblDeadband->AutoSize = true;
            this->lblDeadband->Location = System::Drawing::Point(282, 22);
            this->lblDeadband->Text = L"Db:";

            this->txtDeadband->Location = System::Drawing::Point(308, 19);
            this->txtDeadband->Size = System::Drawing::Size(42, 23);
            this->txtDeadband->Text = L"0";

            this->btnSendTune->Location = System::Drawing::Point(10, 48);
            this->btnSendTune->Size = System::Drawing::Size(85, 26);
            this->btnSendTune->Text = L"SEND";
            this->btnSendTune->UseVisualStyleBackColor = true;
            this->btnSendTune->Click += gcnew System::EventHandler(this, &MainForm::btnSendTune_Click);

            this->btnDefaultTune->Location = System::Drawing::Point(105, 48);
            this->btnDefaultTune->Size = System::Drawing::Size(85, 26);
            this->btnDefaultTune->Text = L"TUNING";
            this->btnDefaultTune->UseVisualStyleBackColor = true;
            this->btnDefaultTune->Click += gcnew System::EventHandler(this, &MainForm::btnDefaultTune_Click);

            this->btnGetTune->Location = System::Drawing::Point(200, 48);
            this->btnGetTune->Size = System::Drawing::Size(85, 26);
            this->btnGetTune->Text = L"GET DATA";
            this->btnGetTune->UseVisualStyleBackColor = true;
            this->btnGetTune->Click += gcnew System::EventHandler(this, &MainForm::btnGetTune_Click);

            this->lblBalStatus->AutoSize = true;
            this->lblBalStatus->Location = System::Drawing::Point(10, 82);
            this->lblBalStatus->Text = L"Fuzzy Can Bang Status: San sang";

            this->lblBalInfo->AutoSize = true;
            this->lblBalInfo->Location = System::Drawing::Point(10, 107);
            this->lblBalInfo->Text = L"Theta: 0.00 deg | Duty u: 0.0 %";

            // ==========================================
            // 6. GroupBox Dieu Khien He Thong
            // ==========================================
            this->grpSystem->Controls->Add(this->btnArm);
            this->grpSystem->Controls->Add(this->btnDisarm);
            this->grpSystem->Controls->Add(this->btnCal);
            this->grpSystem->Controls->Add(this->btnResetChart);
            this->grpSystem->Controls->Add(this->lblTrim);
            this->grpSystem->Controls->Add(this->txtTrim);
            this->grpSystem->Controls->Add(this->btnSendTrim);
            this->grpSystem->Controls->Add(this->btnAutoTrim);
            this->grpSystem->Controls->Add(this->lblTrimHint);
            this->grpSystem->Controls->Add(this->lblSysNotice);
            this->grpSystem->Font = (gcnew System::Drawing::Font(L"Segoe UI", 9, System::Drawing::FontStyle::Regular));
            this->grpSystem->Location = System::Drawing::Point(12, 605);
            this->grpSystem->Name = L"grpSystem";
            this->grpSystem->Size = System::Drawing::Size(360, 135);
            this->grpSystem->TabIndex = 5;
            this->grpSystem->TabStop = false;
            this->grpSystem->Text = L"Dieu Khien He Thong";

            this->btnArm->Location = System::Drawing::Point(10, 24);
            this->btnArm->Size = System::Drawing::Size(78, 30);
            this->btnArm->Text = L"ARM";
            this->btnArm->UseVisualStyleBackColor = true;
            this->btnArm->Click += gcnew System::EventHandler(this, &MainForm::btnArm_Click);

            this->btnDisarm->Location = System::Drawing::Point(94, 24);
            this->btnDisarm->Size = System::Drawing::Size(78, 30);
            this->btnDisarm->Text = L"DISARM";
            this->btnDisarm->UseVisualStyleBackColor = true;
            this->btnDisarm->Click += gcnew System::EventHandler(this, &MainForm::btnDisarm_Click);

            this->btnCal->Location = System::Drawing::Point(178, 24);
            this->btnCal->Size = System::Drawing::Size(78, 30);
            this->btnCal->Text = L"CAL (Zero)";
            this->btnCal->UseVisualStyleBackColor = true;
            this->btnCal->Click += gcnew System::EventHandler(this, &MainForm::btnCal_Click);

            this->btnResetChart->Location = System::Drawing::Point(262, 24);
            this->btnResetChart->Size = System::Drawing::Size(88, 30);
            this->btnResetChart->Text = L"XOA DO THI";
            this->btnResetChart->UseVisualStyleBackColor = true;
            this->btnResetChart->Click += gcnew System::EventHandler(this, &MainForm::btnResetChart_Click);

            // Hang Trim: goc can bang (mrad) ma vong vi tri giu quanh do
            this->lblTrim->AutoSize = true;
            this->lblTrim->Location = System::Drawing::Point(8, 66);
            this->lblTrim->Text = L"Trim (mrad):";

            this->txtTrim->Location = System::Drawing::Point(82, 63);
            this->txtTrim->Size = System::Drawing::Size(45, 23);
            this->txtTrim->Text = L"-16";

            this->btnSendTrim->Location = System::Drawing::Point(132, 61);
            this->btnSendTrim->Size = System::Drawing::Size(55, 26);
            this->btnSendTrim->Text = L"SET";
            this->btnSendTrim->UseVisualStyleBackColor = true;
            this->btnSendTrim->Click += gcnew System::EventHandler(this, &MainForm::btnSendTrim_Click);

            this->btnAutoTrim->Location = System::Drawing::Point(192, 61);
            this->btnAutoTrim->Size = System::Drawing::Size(158, 26);
            this->btnAutoTrim->Text = L"AP DUNG TRIM GOI Y";
            this->btnAutoTrim->UseVisualStyleBackColor = true;
            this->btnAutoTrim->Click += gcnew System::EventHandler(this, &MainForm::btnAutoTrim_Click);

            this->lblTrimHint->AutoSize = true;
            this->lblTrimHint->Location = System::Drawing::Point(8, 93);
            this->lblTrimHint->Text = L"Trim goi y: chua du du lieu (can dung yen 3 s)";

            this->lblSysNotice->AutoSize = true;
            this->lblSysNotice->Font = (gcnew System::Drawing::Font(L"Segoe UI", 8.25F, System::Drawing::FontStyle::Italic));
            this->lblSysNotice->Location = System::Drawing::Point(8, 113);
            this->lblSysNotice->Text = L"Luu y: Calib can bang khi xe o vi tri dung can bang.";
            this->lblSysNotice->Visible = false;

            // Tu dong hieu chinh goc can bang (trim): 1 lan sau moi lan ARM va khi bam HOME
            this->chkAutoTrim->AutoSize = true;
            this->chkAutoTrim->Location = System::Drawing::Point(10, 110);
            this->chkAutoTrim->Text = L"Tu dong hieu chinh trim (sau ARM, khi HOME)";
            this->chkAutoTrim->Checked = true;
            this->chkAutoTrim->TabStop = false;
            this->grpSystem->Controls->Add(this->chkAutoTrim);

            // ==========================================
            // GroupBoxes cho 3 Do Thi (Cot ben phai: Gom gon lai, khong gian)
            // ==========================================
            // 1. Vi Tri - Profile Graph
            this->grpChartPos->Controls->Add(this->chartPosition);
            this->grpChartPos->Font = (gcnew System::Drawing::Font(L"Segoe UI", 9, System::Drawing::FontStyle::Regular));
            this->grpChartPos->Location = System::Drawing::Point(382, 10);
            this->grpChartPos->Name = L"grpChartPos";
            this->grpChartPos->Size = System::Drawing::Size(540, 224);
            this->grpChartPos->TabIndex = 6;
            this->grpChartPos->TabStop = false;
            this->grpChartPos->Text = L"Vi Tri - Profile Graph";

            this->chartPosition->BackColor = System::Drawing::Color::White;
            this->chartPosition->Location = System::Drawing::Point(6, 16);
            this->chartPosition->Name = L"chartPosition";
            this->chartPosition->Size = System::Drawing::Size(528, 200);
            this->chartPosition->TabIndex = 0;

            // 2. Goc Nghieng - Profile Graph
            this->grpChartAngle->Controls->Add(this->chartAngle);
            this->grpChartAngle->Font = (gcnew System::Drawing::Font(L"Segoe UI", 9, System::Drawing::FontStyle::Regular));
            this->grpChartAngle->Location = System::Drawing::Point(382, 238);
            this->grpChartAngle->Name = L"grpChartAngle";
            this->grpChartAngle->Size = System::Drawing::Size(540, 224);
            this->grpChartAngle->TabIndex = 7;
            this->grpChartAngle->TabStop = false;
            this->grpChartAngle->Text = L"Goc Nghieng - Profile Graph";

            this->chartAngle->BackColor = System::Drawing::Color::White;
            this->chartAngle->Location = System::Drawing::Point(6, 16);
            this->chartAngle->Name = L"chartAngle";
            this->chartAngle->Size = System::Drawing::Size(528, 200);
            this->chartAngle->TabIndex = 0;

            // 3. Tin Hieu Dieu Khien - Profile Graph
            this->grpChartControl->Controls->Add(this->chartControl);
            this->grpChartControl->Font = (gcnew System::Drawing::Font(L"Segoe UI", 9, System::Drawing::FontStyle::Regular));
            this->grpChartControl->Location = System::Drawing::Point(382, 466);
            this->grpChartControl->Name = L"grpChartControl";
            this->grpChartControl->Size = System::Drawing::Size(540, 274);
            this->grpChartControl->TabIndex = 8;
            this->grpChartControl->TabStop = false;
            this->grpChartControl->Text = L"Tin Hieu Dieu Khien - Profile Graph";

            this->chartControl->BackColor = System::Drawing::Color::White;
            this->chartControl->Location = System::Drawing::Point(6, 16);
            this->chartControl->Name = L"chartControl";
            this->chartControl->Size = System::Drawing::Size(528, 250);
            this->chartControl->TabIndex = 0;

            // ==========================================
            // 7. GroupBox Lai Xe (cot ngoai cung ben phai)
            // ==========================================
            this->grpDrive->Controls->Add(this->lblDriveSpeed);
            this->grpDrive->Controls->Add(this->txtDriveSpeed);
            this->grpDrive->Controls->Add(this->lblDriveTurn);
            this->grpDrive->Controls->Add(this->txtDriveTurn);
            this->grpDrive->Controls->Add(this->btnFwd);
            this->grpDrive->Controls->Add(this->btnBack);
            this->grpDrive->Controls->Add(this->btnLeft);
            this->grpDrive->Controls->Add(this->btnRight);
            this->grpDrive->Controls->Add(this->lblDriveHint);
            this->grpDrive->Font = (gcnew System::Drawing::Font(L"Segoe UI", 9, System::Drawing::FontStyle::Regular));
            this->grpDrive->Location = System::Drawing::Point(930, 10);
            this->grpDrive->Name = L"grpDrive";
            this->grpDrive->Size = System::Drawing::Size(200, 330);
            this->grpDrive->TabStop = false;
            this->grpDrive->Text = L"Lai Xe (giu nut)";

            this->lblDriveSpeed->AutoSize = true;
            this->lblDriveSpeed->Location = System::Drawing::Point(10, 26);
            this->lblDriveSpeed->Text = L"Toc do (mm/s):";
            this->txtDriveSpeed->Location = System::Drawing::Point(115, 23);
            this->txtDriveSpeed->Size = System::Drawing::Size(70, 23);
            this->txtDriveSpeed->Text = L"100";

            this->lblDriveTurn->AutoSize = true;
            this->lblDriveTurn->Location = System::Drawing::Point(10, 57);
            this->lblDriveTurn->Text = L"Muc re (0-150):";
            this->txtDriveTurn->Location = System::Drawing::Point(115, 54);
            this->txtDriveTurn->Size = System::Drawing::Size(70, 23);
            this->txtDriveTurn->Text = L"80";

            System::Drawing::Font^ driveFont = gcnew System::Drawing::Font(L"Segoe UI", 9, System::Drawing::FontStyle::Bold);
            this->btnFwd->Location = System::Drawing::Point(57, 92);
            this->btnFwd->Size = System::Drawing::Size(86, 50);
            this->btnFwd->Text = L"TOI (W)";
            this->btnLeft->Location = System::Drawing::Point(8, 148);
            this->btnLeft->Size = System::Drawing::Size(86, 50);
            this->btnLeft->Text = L"TRAI (A)";
            this->btnRight->Location = System::Drawing::Point(106, 148);
            this->btnRight->Size = System::Drawing::Size(86, 50);
            this->btnRight->Text = L"PHAI (D)";
            this->btnBack->Location = System::Drawing::Point(57, 204);
            this->btnBack->Size = System::Drawing::Size(86, 50);
            this->btnBack->Text = L"LUI (S)";
            cli::array<System::Windows::Forms::Button^>^ pad = { this->btnFwd, this->btnBack, this->btnLeft, this->btnRight };
            for each (System::Windows::Forms::Button^ b in pad)
            {
                b->Font = driveFont;
                b->UseVisualStyleBackColor = true;
                b->TabStop = false;
                b->MouseDown += gcnew System::Windows::Forms::MouseEventHandler(this, &MainForm::DriveButton_MouseDown);
                b->MouseUp += gcnew System::Windows::Forms::MouseEventHandler(this, &MainForm::DriveButton_MouseUp);
                b->MouseLeave += gcnew System::EventHandler(this, &MainForm::DriveButton_MouseLeave);
            }

            this->lblDriveHint->Location = System::Drawing::Point(10, 262);
            this->lblDriveHint->Size = System::Drawing::Size(182, 60);
            this->lblDriveHint->Font = (gcnew System::Drawing::Font(L"Segoe UI", 8.25F, System::Drawing::FontStyle::Italic));
            this->lblDriveHint->Text = L"Giu nut (hoac phim W A S D) de chay, tha ra xe tu dung. Can ARM truoc. Toc do toi da 200 mm/s.";

            this->KeyPreview = true;
            this->KeyDown += gcnew System::Windows::Forms::KeyEventHandler(this, &MainForm::MainForm_KeyDown);
            this->KeyUp += gcnew System::Windows::Forms::KeyEventHandler(this, &MainForm::MainForm_KeyUp);
            this->Deactivate += gcnew System::EventHandler(this, &MainForm::MainForm_Deactivate);

            // Timer & MainForm Form Settings
            this->timerChart->Interval = 40;
            this->timerChart->Tick += gcnew System::EventHandler(this, &MainForm::timerChart_Tick);

            this->AutoScaleDimensions = System::Drawing::SizeF(7, 15);
            this->AutoScaleMode = System::Windows::Forms::AutoScaleMode::Font;
            this->ClientSize = System::Drawing::Size(1140, 750);
            this->Controls->Add(this->grpDrive);
            this->Controls->Add(this->grpChartControl);
            this->Controls->Add(this->grpChartAngle);
            this->Controls->Add(this->grpChartPos);
            this->Controls->Add(this->grpSystem);
            this->Controls->Add(this->grpBalFuzzy);
            this->Controls->Add(this->grpPosSetting);
            this->Controls->Add(this->grpPosFuzzy);
            this->Controls->Add(this->grpReceive);
            this->Controls->Add(this->grpConnection);
            this->FormBorderStyle = System::Windows::Forms::FormBorderStyle::FixedSingle;
            this->MaximizeBox = false;
            this->Name = L"MainForm";
            this->StartPosition = System::Windows::Forms::FormStartPosition::CenterScreen;
            this->Text = L"Xe Can Bang Fuzzy PD Control ";
            this->FormClosing += gcnew System::Windows::Forms::FormClosingEventHandler(this, &MainForm::MainForm_FormClosing);
            this->Load += gcnew System::EventHandler(this, &MainForm::MainForm_Load);

            this->grpConnection->ResumeLayout(false);
            this->grpConnection->PerformLayout();
            this->grpReceive->ResumeLayout(false);
            this->grpReceive->PerformLayout();
            this->grpPosFuzzy->ResumeLayout(false);
            this->grpPosFuzzy->PerformLayout();
            this->grpPosSetting->ResumeLayout(false);
            this->grpPosSetting->PerformLayout();
            this->grpBalFuzzy->ResumeLayout(false);
            this->grpBalFuzzy->PerformLayout();
            this->grpSystem->ResumeLayout(false);
            this->grpSystem->PerformLayout();
            this->grpChartPos->ResumeLayout(false);
            this->grpChartAngle->ResumeLayout(false);
            this->grpChartControl->ResumeLayout(false);
            (cli::safe_cast<System::ComponentModel::ISupportInitialize^>(this->chartPosition))->EndInit();
            (cli::safe_cast<System::ComponentModel::ISupportInitialize^>(this->chartAngle))->EndInit();
            (cli::safe_cast<System::ComponentModel::ISupportInitialize^>(this->chartControl))->EndInit();
            this->ResumeLayout(false);
        }

    private:
        void MainForm_Load(System::Object^ sender, System::EventArgs^ e)
        {
            InitCharts();
            ScanComPorts();
            cboBaud->SelectedIndex = 0;
            this->ActiveControl = nullptr;   // khong focus o nhap de phim W A S D lai xe duoc ngay
        }

        // Cau hinh do thi: Nen trang, o luoi ro rang, truc X luon chay tu 0 va gom gon du lieu
        void InitCharts()
        {
            SetupChartAreaAndLegend(chartPosition, -10.0, 10.0, 5.0);   // cm
            SetupChartAreaAndLegend(chartAngle, -10.0, 10.0, 5.0);
            SetupChartAreaAndLegend(chartControl, -50.0, 50.0, 25.0);

            // Series cho chartPosition
            chartPosition->Series->Clear();
            Series^ sPosActual = gcnew Series(L"x thuc te (cm)");
            sPosActual->ChartType = SeriesChartType::FastLine;
            sPosActual->Color = Color::Red;
            sPosActual->BorderWidth = 2;
            Series^ sPosRef = gcnew Series(L"x_ref dat (cm)");
            sPosRef->ChartType = SeriesChartType::FastLine;
            sPosRef->Color = Color::Black;
            sPosRef->BorderWidth = 1;
            sPosRef->BorderDashStyle = ChartDashStyle::Dash;
            chartPosition->Series->Add(sPosActual);
            chartPosition->Series->Add(sPosRef);

            // Series cho chartAngle
            chartAngle->Series->Clear();
            Series^ sAngleActual = gcnew Series(L"Theta thuc te (do)");
            sAngleActual->ChartType = SeriesChartType::FastLine;
            sAngleActual->Color = Color::Red;
            sAngleActual->BorderWidth = 2;
            Series^ sAngleRef = gcnew Series(L"Theta_ref (do)");
            sAngleRef->ChartType = SeriesChartType::FastLine;
            sAngleRef->Color = Color::Black;
            sAngleRef->BorderWidth = 1;
            sAngleRef->BorderDashStyle = ChartDashStyle::Dash;
            chartAngle->Series->Add(sAngleActual);
            chartAngle->Series->Add(sAngleRef);

            // Series cho chartControl
            chartControl->Series->Clear();
            Series^ sDuty = gcnew Series(L"Duty u (%)");
            sDuty->ChartType = SeriesChartType::FastLine;
            sDuty->Color = Color::Red;
            sDuty->BorderWidth = 2;
            chartControl->Series->Add(sDuty);
        }

        void SetupChartAreaAndLegend(Chart^ chart, double yMin, double yMax, double yInterval)
        {
            chart->ChartAreas->Clear();
            chart->Legends->Clear();
            chart->Titles->Clear();

            chart->BackColor = Color::White;

            ChartArea^ area = gcnew ChartArea(L"MainArea");
            area->BackColor = Color::White;
            area->BorderColor = Color::Gray;
            area->BorderDashStyle = ChartDashStyle::Solid;
            area->Position->Auto = false;
            area->Position->X = 2.0F;
            area->Position->Y = 3.0F;
            area->Position->Width = 96.0F;
            area->Position->Height = 94.0F;

            // Truc X luon bat dau tu 0 (don vi giay)
            area->AxisX->Minimum = 0.0;
            area->AxisX->Maximum = 10.0;
            area->AxisX->Interval = 2.0;
            area->AxisX->IsMarginVisible = false;
            area->AxisX->LabelStyle->Format = L"0";
            area->AxisX->MajorGrid->Enabled = true;
            area->AxisX->MajorGrid->LineColor = Color::FromArgb(180, 180, 180);
            area->AxisX->MajorGrid->LineDashStyle = ChartDashStyle::Solid;
            area->AxisX->LineColor = Color::FromArgb(100, 100, 100);
            area->AxisX->LabelStyle->ForeColor = Color::Black;

            // Luoi truc Y
            area->AxisY->Minimum = yMin;
            area->AxisY->Maximum = yMax;
            area->AxisY->Interval = yInterval;
            area->AxisY->MajorGrid->Enabled = true;
            area->AxisY->MajorGrid->LineColor = Color::FromArgb(180, 180, 180);
            area->AxisY->MajorGrid->LineDashStyle = ChartDashStyle::Solid;
            area->AxisY->LineColor = Color::FromArgb(100, 100, 100);
            area->AxisY->LabelStyle->ForeColor = Color::Black;

            chart->ChartAreas->Add(area);

            // Legend nam gon ben trong goc phai tren cua do thi
            Legend^ legend = gcnew Legend(L"MainLegend");
            legend->IsDockedInsideChartArea = true;
            legend->DockedToChartArea = L"MainArea";
            legend->BackColor = Color::FromArgb(215, 255, 255, 255);
            legend->ForeColor = Color::Black;
            legend->Docking = Docking::Top;
            legend->Alignment = StringAlignment::Far;
            legend->Font = (gcnew System::Drawing::Font(L"Segoe UI", 8.0F));
            chart->Legends->Add(legend);
        }

        void ResetCharts()
        {
            timeStep = 0;
            for (int i = 0; i < chartPosition->Series->Count; i++) chartPosition->Series[i]->Points->Clear();
            for (int i = 0; i < chartAngle->Series->Count; i++) chartAngle->Series[i]->Points->Clear();
            for (int i = 0; i < chartControl->Series->Count; i++) chartControl->Series[i]->Points->Clear();

            ResetAxisXY(chartPosition, -10.0, 10.0, 5.0);   // cm
            ResetAxisXY(chartAngle, -10.0, 10.0, 5.0);
            ResetAxisXY(chartControl, -50.0, 50.0, 25.0);
        }

        void ResetAxisXY(Chart^ chart, double yMin, double yMax, double yInterval)
        {
            ChartArea^ area = chart->ChartAreas[0];
            area->AxisX->Minimum = 0.0;
            area->AxisX->Maximum = 10.0;
            area->AxisX->Interval = 2.0;
            area->AxisY->Minimum = yMin;
            area->AxisY->Maximum = yMax;
            area->AxisY->Interval = yInterval;
        }

        void ScanComPorts()
        {
            cboPort->Items->Clear();
            cli::array<String^>^ ports = SerialPort::GetPortNames();
            cboPort->Items->AddRange(ports);
            if (ports->Length > 0)
            {
                cboPort->SelectedIndex = 0;
            }
        }

        void btnScan_Click(System::Object^ sender, System::EventArgs^ e)
        {
            ScanComPorts();
        }

        void SendCommand(String^ cmd)
        {
            if (serialPort1->IsOpen)
            {
                try
                {
                    serialPort1->Write(cmd + L"\r\n");
                }
                catch (Exception^) {}
            }
        }

        void btnConnect_Click(System::Object^ sender, System::EventArgs^ e)
        {
            if (!serialPort1->IsOpen)
            {
                if (cboPort->SelectedItem == nullptr)
                {
                    MessageBox::Show(L"Vui long chon cong COM ", L"Thong bao", MessageBoxButtons::OK, MessageBoxIcon::Warning);
                    return;
                }

                try
                {
                    serialPort1->PortName = cboPort->SelectedItem->ToString();
                    serialPort1->BaudRate = Int32::Parse(cboBaud->SelectedItem->ToString());
                    serialPort1->DataReceived += gcnew SerialDataReceivedEventHandler(this, &MainForm::serialPort1_DataReceived);
                    serialPort1->Open();

                    btnConnect->Text = L"Close Port";
                    lblStatusSerial->Text = L"Status: Connected (" + serialPort1->PortName + L")";
                    cboPort->Enabled = false;
                    cboBaud->Enabled = false;
                    ResetCharts();
                    hasTelemetry = false;
                    xRefSynced = false;
                    needLogOn = true;
                    connectTicks = 0;
                    timerChart->Start();

                    // Hoi trang thai de dong bo target_mm (x_ref) truoc khi bat log
                    SendCommand(L"status");
                    trimKnown = false;
                    ResetTrimWindow();
                }
                catch (Exception^ ex)
                {
                    MessageBox::Show(L"Loi ket noi cong COM: " + ex->Message, L"Loi", MessageBoxButtons::OK, MessageBoxIcon::Error);
                }
            }
            else
            {
                CloseConnection();
            }
        }

        void CloseConnection()
        {
            try
            {
                timerChart->Stop();
                if (serialPort1->IsOpen)
                {
                    SendCommand(L"log off");
                    serialPort1->DataReceived -= gcnew SerialDataReceivedEventHandler(this, &MainForm::serialPort1_DataReceived);
                    serialPort1->Close();
                }
            }
            catch (Exception^) {}

            btnConnect->Text = L"Open Port";
            lblStatusSerial->Text = L"Status: Disconnected";
            lblStatusSerial->ForeColor = SystemColors::ControlText;
            hasTelemetry = false;
            cboPort->Enabled = true;
            cboBaud->Enabled = true;
        }

        void serialPort1_DataReceived(System::Object^ sender, SerialDataReceivedEventArgs^ e)
        {
            try
            {
                while (serialPort1->IsOpen && serialPort1->BytesToRead > 0)
                {
                    String^ line = serialPort1->ReadLine()->Trim();

                    // Them vao bo dem nhan an toan
                    System::Threading::Monitor::Enter(rxLock);
                    try
                    {
                        rxBuffer += line + L"\r\n";
                    }
                    finally
                    {
                        System::Threading::Monitor::Exit(rxLock);
                    }

                    // Dinh dang dong log tu robot.c: L <now_ms> <pitch_mrad> <ref_mrad> <rate_mrads> <duty_pm> <x_mm>
                    if (line->StartsWith(L"L "))
                    {
                        cli::array<String^>^ parts = line->Split(gcnew cli::array<Char>(1) { ' ' }, StringSplitOptions::RemoveEmptyEntries);
                        if (parts->Length >= 7)
                        {
                            int pitch_mrad = Int32::Parse(parts[2]);
                            int ref_mrad = Int32::Parse(parts[3]);
                            int duty_pm = Int32::Parse(parts[5]);
                            int x_mm = Int32::Parse(parts[6]);

                            curTheta = (float)pitch_mrad * 0.05729578f;     // mrad -> do
                            curThetaRef = (float)ref_mrad * 0.05729578f;   // mrad -> do
                            curU = (float)duty_pm * 0.1f;                  // permille -> %
                            curX = (float)x_mm * 0.001f;                   // mm -> met
                            // Firmware moi: L t pitch ref rate duty x xref armed
                            int xref_mm = 0;
                            int armed = 0;
                            if (parts->Length >= 9 && Int32::TryParse(parts[7], xref_mm) &&
                                Int32::TryParse(parts[8], armed))
                            {
                                fwReportsXRef = true;
                                if (armed != 0 && !fwArmed)
                                {
                                    autoTrimPending = true;   // vua ARM (ke ca tu ARM)
                                    ResetTrimWindow();        // bo du lieu luc chua ARM
                                }
                                fwArmed = armed != 0;
                                curXRef = (float)xref_mm * 0.001f;      // x_ref that tu firmware
                                xRefSynced = true;
                            }
                            // Firmware moi: luu co ARM cua tung mau; firmware cu: dung duty khac 0
                            AddTrimSample(ref_mrad, x_mm, fwReportsXRef ? (fwArmed ? 1 : 0) : duty_pm);
                            lastTelemetryTick = Environment::TickCount;
                            if (!xRefSynced)
                            {
                                curXRef = curX;
                            }
                            hasTelemetry = true;
                        }
                    }
                    else if (line->Contains(L"target_mm="))
                    {
                        cli::array<String^>^ parts = line->Split(gcnew cli::array<Char>(1) { ' ' }, StringSplitOptions::RemoveEmptyEntries);
                        for each (String^ p in parts)
                        {
                            int val = 0;
                            if (p->StartsWith(L"x_mm=") && Int32::TryParse(p->Substring(5), val))
                            {
                                curX = (float)val * 0.001f;
                            }
                            else if (p->StartsWith(L"target_mm=") && Int32::TryParse(p->Substring(10), val))
                            {
                                curXRef = (float)val * 0.001f;
                                xRefSynced = true;
                            }
                            else if (p->StartsWith(L"pitch_mrad=") && Int32::TryParse(p->Substring(11), val))
                            {
                                curTheta = (float)val * 0.05729578f;
                            }
                            else if (p->StartsWith(L"ref_mrad=") && Int32::TryParse(p->Substring(9), val))
                            {
                                curThetaRef = (float)val * 0.05729578f;
                            }
                            else if (p->StartsWith(L"duty_pm=") && Int32::TryParse(p->Substring(8), val))
                            {
                                curU = (float)val * 0.1f;
                            }
                        }
                        hasTelemetry = true;
                        lastTelemetryTick = Environment::TickCount;
                    }
                    else if (line->StartsWith(L"OK armed"))
                    {
                        curX = 0.0f;
                        curXRef = 0.0f;
                        xRefSynced = true;
                        ResetTrimWindow();
                    }
                    else if (line->StartsWith(L"trim balance_mrad="))
                    {
                        int val = 0;
                        if (Int32::TryParse(line->Substring(18), val))
                        {
                            trimCurrent = val;
                            trimKnown = true;
                            trimTextDirty = true;
                            // Doi trim thi goc dat doi theo: bo du lieu cu de goi y moi khong bi lan
                            ResetTrimWindow();
                        }
                    }
                    else if (line->StartsWith(L"OK disarmed") || line->StartsWith(L"OK home") ||
                             line->StartsWith(L"OK move"))
                    {
                        ResetTrimWindow();
                    }
                    else if (line->StartsWith(L"$DATA"))
                    {
                        cli::array<String^>^ parts = line->Split(',');
                        if (parts->Length >= 6)
                        {
                            float x, th, u, xr, thr;
                            if (Single::TryParse(parts[1], System::Globalization::NumberStyles::Any, System::Globalization::CultureInfo::InvariantCulture, x)) curX = x;
                            if (Single::TryParse(parts[2], System::Globalization::NumberStyles::Any, System::Globalization::CultureInfo::InvariantCulture, th)) curTheta = th;
                            if (Single::TryParse(parts[3], System::Globalization::NumberStyles::Any, System::Globalization::CultureInfo::InvariantCulture, u)) curU = u;
                            if (Single::TryParse(parts[4], System::Globalization::NumberStyles::Any, System::Globalization::CultureInfo::InvariantCulture, xr)) curXRef = xr;
                            if (Single::TryParse(parts[5], System::Globalization::NumberStyles::Any, System::Globalization::CultureInfo::InvariantCulture, thr)) curThetaRef = thr;
                        }
                    }
                }
            }
            catch (Exception^) {}
        }

        void timerChart_Tick(System::Object^ sender, System::EventArgs^ e)
        {
            // Tu dong trim mot lan sau ARM, khi xe da dung yen 3 s
            if (autoTrimPending && chkAutoTrim->Checked && trimSuggestValid && driveDir == 0)
            {
                // Neu can doi qua 20 mrad thi firmware chi nhan 20: giu pending de chinh tiep lan sau
                autoTrimPending = ApplySuggestedTrim() > TRIM_MAX_STEP;
            }

            // Lai xe: gui lai lenh drive moi 120 ms khi dang giu nut
            // (firmware tu phanh neu 300 ms khong nhan duoc lenh)
            if (driveDir != 0)
            {
                driveTicks++;
                if (driveTicks >= 3)
                {
                    driveTicks = 0;
                    SendDrive();
                }
            }

            if (needLogOn)
            {
                connectTicks++;
                if (connectTicks == 2)
                {
                    SendCommand(L"trim");   // doc trim hien tai cua firmware
                }
                if ((xRefSynced && connectTicks >= 3) || connectTicks >= 4)
                {
                    SendCommand(L"log on");
                    needLogOn = false;
                }
            }

            // Mat du lieu: board khong gui dong L trong 1 s (reset, rut USB, treo).
            // Khong ve tiep gia tri cu de tranh hieu nham la xe dang dung yen.
            bool stale = hasTelemetry && serialPort1->IsOpen &&
                         Environment::TickCount - lastTelemetryTick > 1000;
            if (stale)
            {
                lblStatusSerial->Text = L"MAT DU LIEU: Close Port roi Open Port lai";
                lblStatusSerial->ForeColor = Color::Red;
            }
            else if (serialPort1->IsOpen && lblStatusSerial->ForeColor == Color::Red)
            {
                lblStatusSerial->Text = L"Status: Connected (" + serialPort1->PortName + L")";
                lblStatusSerial->ForeColor = SystemColors::ControlText;
            }

            if (hasTelemetry && !stale)
            {
                double tSec = (double)timeStep * 0.04;
                timeStep++;

                // Cap nhat do thi bat dau tu t = 0
                chartPosition->Series[0]->Points->AddXY(tSec, curX * 100.0);      // m -> cm
                chartPosition->Series[1]->Points->AddXY(tSec, curXRef * 100.0);

                chartAngle->Series[0]->Points->AddXY(tSec, curTheta);
                chartAngle->Series[1]->Points->AddXY(tSec, curThetaRef);

                chartControl->Series[0]->Points->AddXY(tSec, curU);

                UpdateChartScales(chartPosition, tSec, 100.0 * Math::Max(Math::Abs(curX), Math::Abs(curXRef)));
                UpdateChartScales(chartAngle, tSec, Math::Max(Math::Abs(curTheta), Math::Abs(curThetaRef)));
                UpdateChartScales(chartControl, tSec, Math::Abs(curU));

                // Cap nhat text thong so hien tai
                lblCurX->Text = String::Format(L"x hien tai: {0:F1} cm", curX * 100.0f);
                if (fwReportsXRef)
                {
                    lblPosSetStatus->Text = fwArmed
                        ? String::Format(L"Vi Tri Status: x_ref = {0:F1} cm | lech = {1:F1} cm",
                                         curXRef * 100.0f, (curX - curXRef) * 100.0f)
                        : L"Vi Tri Status: xe chua ARM";
                }
                if (trimTextDirty && !txtTrim->Focused)
                {
                    txtTrim->Text = trimCurrent.ToString();
                    trimTextDirty = false;
                }
                lblBalInfo->Text = String::Format(L"Theta: {0:F2} deg | Duty u: {1:F1} %", curTheta, curU);
                UpdateTrimHint();
            }

            // Cap nhat Receive Data text box
            String^ newText = nullptr;
            System::Threading::Monitor::Enter(rxLock);
            try
            {
                if (rxBuffer->Length > 0)
                {
                    newText = rxBuffer;
                    rxBuffer = L"";
                }
            }
            finally
            {
                System::Threading::Monitor::Exit(rxLock);
            }

            if (newText != nullptr)
            {
                txtReceive->AppendText(newText);
                if (txtReceive->TextLength > 8000)
                {
                    txtReceive->Text = txtReceive->Text->Substring(txtReceive->TextLength - 2500);
                }
                txtReceive->SelectionStart = txtReceive->TextLength;
                txtReceive->ScrollToCaret();
            }
        }

        void UpdateChartScales(Chart^ chart, double tSec, double absY)
        {
            // Giu hieu nang neu chay qua lau bang cach nen 1/2 so diem ma van giu diem t = 0
            for (int i = 0; i < chart->Series->Count; i++)
            {
                if (chart->Series[i]->Points->Count > 8000)
                {
                    for (int k = chart->Series[i]->Points->Count - 2; k >= 1; k -= 2)
                    {
                        chart->Series[i]->Points->RemoveAt(k);
                    }
                }
            }

            ChartArea^ area = chart->ChartAreas[0];

            // Truc X luon chay tu 0 va gom toan bo du lieu vao khung nhin
            double xMax = 10.0;
            double xInt = 2.0;
            if (tSec > 300.0) { xMax = Math::Ceiling(tSec / 100.0) * 100.0; xInt = xMax / 5.0; }
            else if (tSec > 120.0) { xMax = 300.0; xInt = 60.0; }
            else if (tSec > 60.0) { xMax = 120.0; xInt = 20.0; }
            else if (tSec > 30.0) { xMax = 60.0; xInt = 10.0; }
            else if (tSec > 20.0) { xMax = 30.0; xInt = 5.0; }
            else if (tSec > 10.0) { xMax = 20.0; xInt = 4.0; }

            area->AxisX->Minimum = 0.0;
            if (area->AxisX->Maximum != xMax)
            {
                area->AxisX->Maximum = xMax;
                area->AxisX->Interval = xInt;
            }

            // Tu dong mo rong truc Y neu tin hieu vuot nguong hien tai (tranh mat net)
            if (absY > area->AxisY->Maximum)
            {
                double newMax = area->AxisY->Maximum * 2.0;
                while (absY > newMax) newMax *= 2.0;
                area->AxisY->Minimum = -newMax;
                area->AxisY->Maximum = newMax;
                area->AxisY->Interval = newMax / 2.0;
            }
        }

        // ==========================================
        // Cac su kien click nut bam
        // ==========================================

        // ==========================================
        // Goi y trim (goc can bang)
        // ==========================================
        void ResetTrimWindow()
        {
            trimCount = 0;
            trimHead = 0;
            trimSuggestValid = false;
            trimXSpan = 0;
        }

        // Goi tu luong nhan serial, moi dong log L (20 ms)
        void AddTrimSample(int ref_mrad, int x_mm, int duty_pm)
        {
            trimRefBuf[trimHead] = ref_mrad;
            trimXBuf[trimHead] = x_mm;
            trimDutyBuf[trimHead] = duty_pm;
            trimHead = (trimHead + 1) % TRIM_WINDOW;
            if (trimCount < TRIM_WINDOW)
            {
                trimCount++;
            }
            if (trimCount < TRIM_WINDOW)
            {
                trimSuggestValid = false;
                return;
            }
            long long sum = 0;
            int xMin = trimXBuf[0];
            int xMax = trimXBuf[0];
            for (int i = 0; i < TRIM_WINDOW; i++)
            {
                sum += trimRefBuf[i];
                xMin = Math::Min(xMin, trimXBuf[i]);
                xMax = Math::Max(xMax, trimXBuf[i]);
            }
            trimSuggest = (int)Math::Round((double)sum / TRIM_WINDOW);
            trimXSpan = xMax - xMin;
            // Khi xe khong ARM, firmware giu nguyen ref va x, duty = 0:
            // goi y luc do la gia tri cu, khong dung duoc.
            int dutyNonZero = 0;
            for (int i = 0; i < TRIM_WINDOW; i++)
            {
                if (trimDutyBuf[i] != 0) dutyNonZero++;
            }
            // Firmware moi: ca 3 s deu phai dang ARM; firmware cu: it nhat nua so mau co duty
            trimArmed = fwReportsXRef ? dutyNonZero == TRIM_WINDOW : dutyNonZero >= TRIM_WINDOW / 2;
            trimSuggestValid = trimArmed && trimXSpan <= TRIM_MAX_X_SPAN;
        }

        void UpdateTrimHint()
        {
            String^ cur = trimKnown ? trimCurrent.ToString() : L"?";
            if (trimCount < TRIM_WINDOW)
            {
                lblTrimHint->Text = String::Format(L"Trim hien tai: {0} | goi y: dang gom du lieu {1}%",
                    cur, trimCount * 100 / TRIM_WINDOW);
            }
            else if (!trimArmed)
            {
                lblTrimHint->Text = String::Format(L"Trim hien tai: {0} | xe chua ARM (duty = 0)", cur);
            }
            else if (!trimSuggestValid)
            {
                lblTrimHint->Text = String::Format(L"Trim hien tai: {0} | xe chua dung yen (x lech {1} mm)",
                    cur, (int)trimXSpan);
            }
            else
            {
                lblTrimHint->Text = String::Format(L"Trim hien tai: {0} | goi y: {1} mrad", cur, (int)trimSuggest);
            }
        }

        void SendTrim(int mrad)
        {
            if (mrad < -87 || mrad > 87)
            {
                MessageBox::Show(L"Trim phai trong khoang -87..87 mrad", L"Loi", MessageBoxButtons::OK, MessageBoxIcon::Error);
                return;
            }
            SendCommand(String::Format(L"trim {0}", mrad));
            txtTrim->Text = mrad.ToString();
        }

        // Nut SET: gui trim nhap tay
        void btnSendTrim_Click(System::Object^ sender, System::EventArgs^ e)
        {
            int mrad = 0;
            if (!Int32::TryParse(txtTrim->Text, mrad))
            {
                MessageBox::Show(L"Trim la so nguyen mrad, vi du 12", L"Loi", MessageBoxButtons::OK, MessageBoxIcon::Error);
                return;
            }
            SendTrim(mrad);
        }

        // Dat trim = goc dat trung binh luc xe dung yen. Tra ve do lech |goi y - trim cu| (mrad).
        int ApplySuggestedTrim()
        {
            int wanted = trimSuggest;
            int diff = trimKnown ? Math::Abs(trimSuggest - trimCurrent) : 0;
            if (trimKnown)
            {
                if (diff < 2)
                {
                    return diff;   // da dung, khong gui
                }
                // Firmware chi nhan doi toi da 20 mrad moi lan khi dang armed
                wanted = Math::Max(trimCurrent - TRIM_MAX_STEP, Math::Min(trimCurrent + TRIM_MAX_STEP, wanted));
            }
            SendTrim(wanted);
            return diff;
        }

        // Nut AP DUNG TRIM GOI Y
        void btnAutoTrim_Click(System::Object^ sender, System::EventArgs^ e)
        {
            if (!trimSuggestValid)
            {
                MessageBox::Show(L"Chua co goi y: de xe ARM va dung yen tai cho khoang 3 s (x dao dong < 20 mm).",
                    L"Thong bao", MessageBoxButtons::OK, MessageBoxIcon::Information);
                return;
            }
            ApplySuggestedTrim();
        }

        // ==========================================
        // Lai xe bang tay
        // ==========================================
        void SendDrive()
        {
            int speed = 100;
            int turn = 80;
            Int32::TryParse(txtDriveSpeed->Text, speed);
            Int32::TryParse(txtDriveTurn->Text, turn);
            speed = Math::Max(0, Math::Min(200, speed));
            turn = Math::Max(0, Math::Min(150, turn));
            int v = 0;
            int t = 0;
            if (driveDir == 1) v = speed;
            else if (driveDir == 2) v = -speed;
            else if (driveDir == 3) t = turn;     // + = quay trai
            else if (driveDir == 4) t = -turn;
            SendCommand(String::Format(L"drive {0} {1}", v, t));
        }

        void StartDrive(int dir)
        {
            if (dir == 0 || driveDir == dir) return;
            driveDir = dir;
            driveTicks = 0;
            SendDrive();
        }

        void StopDrive()
        {
            if (driveDir == 0) return;
            driveDir = 0;
            SendCommand(L"drive 0 0");
        }

        int DirOfButton(System::Object^ sender)
        {
            if (sender == btnFwd) return 1;
            if (sender == btnBack) return 2;
            if (sender == btnLeft) return 3;
            if (sender == btnRight) return 4;
            return 0;
        }

        void DriveButton_MouseDown(System::Object^ sender, System::Windows::Forms::MouseEventArgs^ e)
        {
            if (e->Button == System::Windows::Forms::MouseButtons::Left) StartDrive(DirOfButton(sender));
        }

        void DriveButton_MouseUp(System::Object^ sender, System::Windows::Forms::MouseEventArgs^ e)
        {
            StopDrive();
        }

        void DriveButton_MouseLeave(System::Object^ sender, System::EventArgs^ e)
        {
            StopDrive();
        }

        int DirOfKey(Keys key)
        {
            if (key == Keys::W) return 1;
            if (key == Keys::S) return 2;
            if (key == Keys::A) return 3;
            if (key == Keys::D) return 4;
            return 0;
        }

        void MainForm_KeyDown(System::Object^ sender, System::Windows::Forms::KeyEventArgs^ e)
        {
            // Dang go so trong o nhap thi khong lai xe
            if (dynamic_cast<TextBox^>(this->ActiveControl) != nullptr) return;
            int dir = DirOfKey(e->KeyCode);
            if (dir != 0)
            {
                StartDrive(dir);
                e->Handled = true;
                e->SuppressKeyPress = true;
            }
        }

        void MainForm_KeyUp(System::Object^ sender, System::Windows::Forms::KeyEventArgs^ e)
        {
            int dir = DirOfKey(e->KeyCode);
            if (dir != 0 && dir == driveDir)
            {
                StopDrive();
                e->Handled = true;
            }
        }

        void MainForm_Deactivate(System::Object^ sender, System::EventArgs^ e)
        {
            StopDrive();   // chuyen sang cua so khac thi dung xe
        }

        // Nut HOME: xe chay ve dung cho luc bam ARM (x = 0) roi dung giu tai do
        void btnHome_Click(System::Object^ sender, System::EventArgs^ e)
        {
            // Xe dang dung yen lech cho: chinh trim truoc de ve dung x = 0
            if (chkAutoTrim->Checked && trimSuggestValid)
            {
                ApplySuggestedTrim();
            }
            SendCommand(L"home");
            curXRef = 0.0f;
            xRefSynced = true;
            lblPosSetStatus->Text = L"Vi Tri Status: Dang ve vi tri ban dau (HOME)";
        }

        // Nut SEND cua Fuzzy Vi Tri (ptune)
        void btnSendPtune_Click(System::Object^ sender, System::EventArgs^ e)
        {
            try
            {
                float ke = Single::Parse(txtKePos->Text, System::Globalization::CultureInfo::InvariantCulture);
                float kde = Single::Parse(txtKdePos->Text, System::Globalization::CultureInfo::InvariantCulture);
                long ku = Int32::Parse(txtKuPos->Text);

                String^ cmd = String::Format(System::Globalization::CultureInfo::InvariantCulture,
                    L"ptune {0:F1} {1:F1} {2}", ke, kde, ku);
                SendCommand(cmd);
                lblPosStatus->Text = L"Fuzzy Vi Tri Status: Da gui ptune";
            }
            catch (Exception^ ex)
            {
                MessageBox::Show(L"Loi gia tri nhap: " + ex->Message, L"Loi", MessageBoxButtons::OK, MessageBoxIcon::Error);
            }
        }

        // Nut TUNING (Reset gia tri mac dinh) cua Fuzzy Vi Tri
        void btnDefaultPtune_Click(System::Object^ sender, System::EventArgs^ e)
        {
            txtKePos->Text = L"8.0";
            txtKdePos->Text = L"6.0";
            txtKuPos->Text = L"60";
            lblPosStatus->Text = L"Fuzzy Vi Tri Status: Mac dinh (Ke=8, Kde=6, Ku=60)";
        }

        // Nut GET DATA cua Fuzzy Vi Tri
        void btnGetPtune_Click(System::Object^ sender, System::EventArgs^ e)
        {
            SendCommand(L"ptune");
            lblPosStatus->Text = L"Fuzzy Vi Tri Status: Dang lay thong so";
        }

        // Nut SENDSETTING cua Cai Dat Vi Tri
        void btnSendSetting_Click(System::Object^ sender, System::EventArgs^ e)
        {
            try
            {
                long mm = Int32::Parse(txtXRef->Text);
                curXRef = curX + (float)mm * 0.001f;
                xRefSynced = true;
                lblPosSetStatus->Text = String::Format(L"Vi Tri Status: Da luu x_ref = {0} mm", mm);
            }
            catch (Exception^ ex)
            {
                MessageBox::Show(L"Loi vi tri mm: " + ex->Message, L"Loi", MessageBoxButtons::OK, MessageBoxIcon::Error);
            }
        }

        // Nut RUN (Chay move)
        void btnRun_Click(System::Object^ sender, System::EventArgs^ e)
        {
            try
            {
                long mm = Int32::Parse(txtXRef->Text);
                curXRef = curX + (float)mm * 0.001f;
                xRefSynced = true;
                String^ cmd = String::Format(L"move {0}", mm);
                SendCommand(cmd);
                lblPosSetStatus->Text = String::Format(L"Vi Tri Status: Dang chay move {0} mm", mm);
            }
            catch (Exception^ ex)
            {
                MessageBox::Show(L"Loi vi tri mm: " + ex->Message, L"Loi", MessageBoxButtons::OK, MessageBoxIcon::Error);
            }
        }

        // Nut STOP (Dung xe)
        void btnStop_Click(System::Object^ sender, System::EventArgs^ e)
        {
            SendCommand(L"stop");
            curXRef = curX;
            xRefSynced = true;
            lblPosSetStatus->Text = L"Vi Tri Status: Da dung (STOP)";
        }

        // Nut SEND cua Fuzzy Can Bang (tune)
        void btnSendTune_Click(System::Object^ sender, System::EventArgs^ e)
        {
            try
            {
                float ke = Single::Parse(txtKeBal->Text, System::Globalization::CultureInfo::InvariantCulture);
                float kde = Single::Parse(txtKdeBal->Text, System::Globalization::CultureInfo::InvariantCulture);
                long max_duty = Int32::Parse(txtMaxDuty->Text);
                long deadband = Int32::Parse(txtDeadband->Text);

                String^ cmd = String::Format(System::Globalization::CultureInfo::InvariantCulture,
                    L"tune {0:F1} {1:F1} {2} {3}", ke, kde, max_duty, deadband);
                SendCommand(cmd);
                lblBalStatus->Text = L"Fuzzy Can Bang Status: Da gui tune";
            }
            catch (Exception^ ex)
            {
                MessageBox::Show(L"Loi gia tri nhap: " + ex->Message, L"Loi", MessageBoxButtons::OK, MessageBoxIcon::Error);
            }
        }

        // Nut TUNING (Reset gia tri mac dinh) cua Fuzzy Can Bang
        void btnDefaultTune_Click(System::Object^ sender, System::EventArgs^ e)
        {
            txtKeBal->Text = L"8.0";
            txtKdeBal->Text = L"0.6";
            txtMaxDuty->Text = L"650";
            txtDeadband->Text = L"0";
            lblBalStatus->Text = L"Fuzzy Can Bang Status: Mac dinh (Ke=8, Kde=0.6, Duty=650)";
        }

        // Nut GET DATA cua Fuzzy Can Bang
        void btnGetTune_Click(System::Object^ sender, System::EventArgs^ e)
        {
            SendCommand(L"tune");
            lblBalStatus->Text = L"Fuzzy Can Bang Status: Dang lay thong so";
        }

        // Nut ARM (Bat he thong)
        void btnArm_Click(System::Object^ sender, System::EventArgs^ e)
        {
            curX = 0.0f;
            curXRef = 0.0f;
            xRefSynced = true;
            SendCommand(L"arm");
        }

        // Nut DISARM (Tat he thong)
        void btnDisarm_Click(System::Object^ sender, System::EventArgs^ e)
        {
            SendCommand(L"disarm");
        }

        // Nut CAL (Calib zero goc)
        void btnCal_Click(System::Object^ sender, System::EventArgs^ e)
        {
            SendCommand(L"cal");
        }

        // Nut XOA DO THI (Dua truc X ve lai 0)
        void btnResetChart_Click(System::Object^ sender, System::EventArgs^ e)
        {
            ResetCharts();
            if (serialPort1->IsOpen)
            {
                SendCommand(L"status");
            }
        }

        void MainForm_FormClosing(System::Object^ sender, System::Windows::Forms::FormClosingEventArgs^ e)
        {
            CloseConnection();
        }
    };
}

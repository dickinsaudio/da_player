#include <assert.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>
#include <thread>

#include <iostream>
#include <fstream>
#include <sys/ioctl.h>
#include <stdio.h>
#include <math.h>

#include <daes67.hpp>
#include <RtMidi.h>


using namespace DAES67;

//////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Data structures and Static Variables
//


//////////////////////////////////////////////////////////////////////////////////////////////////////////////
// Event handlers
//
static bool g_running = true;
static void sig_handler(int sig)
{
	(void) sig;
	g_running = false;
}


///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// HELPER FUNCTIONS
// wav reader

struct wav_t
{
	int			length;
	int			channels;
	int			rate;
	int16_t*	data;
};

wav_t* wav_load (char* file)
{
	wav_t *p;
	FILE *f;
	int ret;
	f = fopen(file,"rb");
	if (f==nullptr) return nullptr;
	uint16_t format;    fseek(f, 20, SEEK_SET); ret=fread(&format, 2, 1, f);			if (format!=1) return 0;
	uint16_t channels;  fseek(f, 22, SEEK_SET); ret=fread(&channels, 2, 1, f);		if (channels<1 || channels>64) return 0;
	uint16_t rate;      fseek(f, 24, SEEK_SET); ret=fread(&rate, 2, 1, f);			
	char chunk[5]; chunk[4]='\0';
	int32_t size;
	ret=fseek(f,12,SEEK_SET);
	ret=fread(&chunk,4,1,f);
	while(!feof(f) && strcmp(chunk,"data")!=0)
	{
		ret=fread(&size,4,1,f);
		ret=fseek(f,size,SEEK_CUR);
		ret=fread(&chunk,4,1,f);
	}
	if (strcmp(chunk,"data")!=0) return nullptr;
	ret=fread(&size,4,1,f);

	p = (wav_t*)calloc(1,sizeof(wav_t));
	p->channels = channels;
	p->length   = size/channels/2;
	p->rate     = rate;

	p->data = (int16_t *)calloc(1,size);
	ret=fread(p->data,size,1,f);

	return p;
}

int				wav_length  (wav_t* p)	{ if (p!=nullptr) return p->length; return 1;}
int				wav_channels(wav_t* p)	{ if (p!=nullptr) return p->channels;  return 0; }
int16_t			wav_get     (wav_t* p, int sample, int channel) { if (p!=nullptr && sample<p->length && channel<p->channels) return p->data[p->channels*sample+channel]; return 0; }
void            wav_destroy (wav_t* p)	{ if (p!=nullptr) { if (p->data != nullptr) free(p->data); free(p); } }


///////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// MAIN DEP CODE

char sEmpty[1] = "";
char *sFile=sEmpty;
float fVol = 0.1;
wav_t *wavs[12] = { nullptr };
int nWavs = 0;
int current_wav = -1;
int next_wav    = -1;
int fade_out    = 0;
float fFade;

float Audio[1024];		// Temporary buffer

void output()
{
    Buffer out;                                         // Connect to Dante Buffers
    if (out.connect("DanteEP")==false) { printf("*** NO DANTE ***\n"); g_running=false; }; // Connect to DanteEP

	struct sched_param param;
	param.sched_priority = sched_get_priority_max(SCHED_FIFO)-60;
    int ret = pthread_setschedparam(pthread_self(), SCHED_FIFO, &param);

	uint64_t nPeriod = 0;
	int      nSample = 0;
	


    while (g_running)                                   // Loop to wait for DEP timer and then
    {                                                   // pull audio from the stretch
		int64_t nPeriod = out.wait(20);	
		if (nPeriod==0) { Warning("RESETTING IN OUTPUT LOOP"); out.clear(); continue; };

		if (next_wav>=0 && fade_out==0) { current_wav = next_wav; next_wav=-1; nSample=0; fFade = 1.0F; };
		if (next_wav>=0 && fade_out>0)  { fade_out--; fFade = fFade * 0.99F; };

		if (current_wav<0) fFade = 0;
		unsigned int nTxHead = (unsigned int) (((nPeriod+2)*out.period()) % out.samples());		// Conservative write ahead
		unsigned int nRxHead = (unsigned int) (((nPeriod-2)*out.period()) % out.samples());		// Conservative read behind

		float wav_gain = fVol * 256 * 256 * fFade;
		float dante_gain = fVol;
		int nWav = wav_channels(wavs[current_wav]);
		int nTx  = std::min(out.tx(), 16);

		for (int n=0; n<out.period(); n++)
		{
			for (int c=0; c<nTx; c++)
			{
				float x = 0;
				
				if (c<nWav && current_wav>=0) x += wav_gain*wav_get(wavs[current_wav],nSample,c);

				x += dante_gain * out.RX(c)[nRxHead];		// Pass through

#define			ATMOS_L        (16 +  0)
#define			ATMOS_R        (16 +  1)
#define			ATMOS_C        (16 +  2)
#define			ATMOS_LFE      (16 +  3)
#define			ATMOS_LS       (16 +  4)
#define			ATMOS_RS       (16 +  5)
#define 		ATMOS_LB       (16 +  6)
#define 		ATMOS_RB       (16 +  7)
#define 		ATMOS_LW       (16 +  8)
#define 		ATMOS_RW       (16 +  9)
#define         ATMOS_LTF	   (16 + 10)
#define         ATMOS_RTF	   (16 + 11)
#define 	    ATMOS_LTS	   (16 + 12)
#define 		ATMOS_RTS	   (16 + 13)
#define         ATMOS_LTB      (16 + 14)
#define         ATMOS_RTB	   (16 + 15)

#define 	    CES_L          (0)
#define 	    CES_LTOP       (1)
#define 	    CES_R          (2)
#define 	    CES_RTOP       (3)
#define         CES_LS 	       (4)
#define         CES_LSTOP      (5)
#define         CES_RS         (6)
#define         CES_RSTOP      (7)
#define         CES_LREAR      (8)
#define         CES_RREAR      (9)
#define         CES_LFE        (10)


				// LEFT LOWER SPEAKER
				if (c==CES_L)     x+= dante_gain          * out.RX(ATMOS_L)[nRxHead];		
				if (c==CES_L)     x+= dante_gain * 0.7071 * out.RX(ATMOS_C)[nRxHead];		
				if (c==CES_L)     x+= dante_gain          * out.RX(ATMOS_LW)[nRxHead];		
				
				if (c==CES_LTOP)  x+= dante_gain          * out.RX(ATMOS_LTF)[nRxHead];		

				if (c==CES_R)     x+= dante_gain          * out.RX(ATMOS_R)[nRxHead];		
				if (c==CES_R)     x+= dante_gain * 0.7071 * out.RX(ATMOS_C)[nRxHead];		
				if (c==CES_R)     x+= dante_gain          * out.RX(ATMOS_RW)[nRxHead];		

				if (c==CES_RTOP)  x+= dante_gain          * out.RX(ATMOS_RTF)[nRxHead];		

				if (c==CES_LS)    x+= dante_gain          * out.RX(ATMOS_LS)[nRxHead];		
				if (c==CES_RS)    x+= dante_gain          * out.RX(ATMOS_RS)[nRxHead];

				if (c==CES_LSTOP) x+= dante_gain          * out.RX(ATMOS_LTS)[nRxHead];		
				if (c==CES_RSTOP) x+= dante_gain          * out.RX(ATMOS_RTS)[nRxHead];

				if (c==CES_LREAR) x+= dante_gain          * out.RX(ATMOS_LB)[nRxHead];
				if (c==CES_LREAR) x+= dante_gain          * out.RX(ATMOS_LTB)[nRxHead];
				
				if (c==CES_RREAR) x+= dante_gain          * out.RX(ATMOS_RB)[nRxHead];
				if (c==CES_RREAR) x+= dante_gain          * out.RX(ATMOS_RTB)[nRxHead];

				if (c==CES_LFE)   x+= dante_gain          * out.RX(ATMOS_LFE)[nRxHead];
				

				if (x >  0x7FFF0000) x = 0x7FFF0000;
				if (x < -0x7FFF0000) x = -0x7FFF0000;
				*((int32_t *)out.TX(c)+nTxHead) = x;
			}
			nTxHead = (nTxHead+1)%out.samples();
			nRxHead = (nRxHead+1)%out.samples();
			nSample++;
			if (nSample >= wav_length(wavs[current_wav])) { nSample=0; current_wav=-1; };
		}
    }
	g_running = false;
}

void control()
{
	printf("Starting MIDI Control Thread\n");
	
	RtMidiIn  midiin(RtMidi::Api::LINUX_ALSA);
  	RtMidiOut midiout;
	std::this_thread::sleep_for(std::chrono::milliseconds(1000));

	int button = 0;

	while(g_running)
	{
		int nPorts = midiin.getPortCount();
		printf("Scanning MIDI Ports - found %d\n",nPorts);
		for ( unsigned int i=0; i<midiin.getPortCount(); i++ ) 
		{
			Debug("Detected MIDI Input device %s",midiin.getPortName(i).c_str());
			if (midiin.getPortName(i).find("RME ARC") == 0)
			{
				midiin.openPort(i);
				midiin.ignoreTypes(true, true, true);
				Debug("Opened MIDI Input device %s",midiin.getPortName(i).c_str());
				break;
			}
		}

		for ( unsigned int i=0; i<midiout.getPortCount(); i++ ) 
		{
			Debug("Detected MIDI Output device %s",midiout.getPortName(i).c_str());
			if (midiout.getPortName(i).find("RME ARC") == 0)
			{
				midiout.openPort(i);
				Debug("Opened MIDI Output device %s",midiout.getPortName(i).c_str());
				break;
			}
		}

		if (!midiin.isPortOpen())
		{
			Debug("No ARC RME Detected - Waiting to scan ports again");
			while (g_running && (midiin.getPortCount() == nPorts))
			{
				for (int n=0; n<100 && g_running; n++)
					std::this_thread::sleep_for(std::chrono::milliseconds(10));
			}
			continue;
		}

		std::vector<unsigned char> message;		// Turn all off
		message.resize(3);
		message[0] = 0x90;
		message[2] = 0x00;
		for (int b=0x36; b<0x45; b++)
		{
			message[1] = b;
			midiout.sendMessage(&message);
		}

		// Turn any on if needed
		//	message[2] = 0x7F;
		//	message[1] = 0x36 + Row1; midiout.sendMessage(&message);
		//	message[1] = 0x3A + Row2; midiout.sendMessage(&message);

		while (g_running)
		{
			std::vector<unsigned char> message;
		 	midiin.getMessage(&message);
			if (message.size()>0)
			{	
				// printf("Got message   Length %2d   %02x %02x %02x %02x %02x\n",(int)message.size(),message[0],message[1],message[2],message[3],message[4]);

				if (message[0]==0x90 && message[2]==0x7F)
				{
					int new_button = message[1] - 0x36;
					if (new_button>=0 && new_button < nWavs)
					{
						next_wav = new_button;
						fade_out = 1000;		// Fade out over 1000 blocks

						message[1] = 0x36 + button;
						message[2] = 0x00;
						midiout.sendMessage(&message);
						message[1] = 0x36 + new_button;
						message[2] = 0x7F;
						midiout.sendMessage(&message);
						button = new_button;
					}
				}

				if (message[0]==0xB0 && message[1]==0x10)
				{
					if (message[2] & 0x40) fVol /= 1.0798F;		// 20dB a rotation
					else                   fVol *= 1.0798F;	    
					if (fVol>4.0)   fVol = 4.0;
					if (fVol<0.001)  fVol = 0.001;
				}
			}	
			else std::this_thread::sleep_for(std::chrono::milliseconds(1));
			
			static int probe=0;
			if  ((probe++ % 5000 == 0) && midiin.getPortCount() != nPorts)
			{
				Debug("Change in MIDI devices - rescan");
				break;
			}
		}
		midiin.closePort();
		midiout.closePort();
	}
}

int main(int argc, char * argv[])
{
	LogMask(LOG_UPTO(LOG_DEBUG));
	LogConsole(LOG_UPTO(LOG_DEBUG));
	int ndB = -20;

	printf("DA Player - DAES67 Dante AES67 Player\n");
	// PARSE COMMAND LINE OPTIONS
	while (argc>1)
	{
		argv++; argc--;		// Skip executable
		if (*argv[0]=='-') switch (tolower(argv[0][1]))
		{
			case 'g' : argv++; argc--; if (!argc) break; sscanf(argv[0],"%d",&ndB); break;  	
			default: printf("Argument Error : Usage  \ndepplayer  [ -g gain_dB  ] file.wav\n"
							"    gain_db Gain to apply in dB     -inf to +20   default -20\n"); exit(0);
		}
		else 
		{ 
			if (nWavs>=sizeof(wavs)/sizeof(wavs[0])) continue;
			printf("Loading WAV File %s\n",argv[0]);
			wav_t *wav = wav_load(argv[0]);
			if (wav==nullptr) continue;
			wavs[nWavs++] = wav;
		}
	}

	if (ndB>10) ndB = 10;
	fVol = powf(10.0F,ndB/20.0F);
	printf("Setting gain to %5.3f for %d dB\n",fVol,ndB);

	signal(SIGINT, sig_handler);
	std::thread *output_thread =  new std::thread(output);
	std::thread *control_thread = new std::thread(control);
	
	while(g_running)
	{
		usleep(20000);
	}
	
	for (int i=0; i<nWavs; i++) wav_destroy(wavs[i]);
	
	usleep(50000);
	output_thread->join();
	control_thread->join();
	return 0;
}

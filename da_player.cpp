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
	f = fopen(file,"rb");
	if (f==nullptr) return nullptr;
	uint16_t format;    fseek(f, 20, SEEK_SET); fread(&format, 2, 1, f);			if (format!=1) return 0;
	uint16_t channels;  fseek(f, 22, SEEK_SET); fread(&channels, 2, 1, f);		if (channels<1 || channels>64) return 0;
	uint16_t rate;      fseek(f, 24, SEEK_SET); fread(&rate, 2, 1, f);			
	char chunk[5]; chunk[4]='\0';
	int32_t size;
	fseek(f,12,SEEK_SET);
	fread(&chunk,4,1,f);
	while(!feof(f) && strcmp(chunk,"data")!=0)
	{
		fread(&size,4,1,f);
		fseek(f,size,SEEK_CUR);
		fread(&chunk,4,1,f);
	}
	if (strcmp(chunk,"data")!=0) return nullptr;
	fread(&size,4,1,f);

	p = (wav_t*)calloc(1,sizeof(wav_t));
	p->channels = channels;
	p->length   = size/channels/2;
	p->rate     = rate;

	p->data = (int16_t *)calloc(1,size);
	fread(p->data,size,1,f);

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
int nLoops = -1;
int ndB  = -20;

void output()
{
    Buffer out;                                         // Connect to Dante Buffers
    if (out.connect("DanteEP")==false) { printf("*** NO DANTE ***\n"); g_running=false; }; // Connect to DanteEP

	struct sched_param param;
	param.sched_priority = sched_get_priority_max(SCHED_FIFO)-60;
    int ret = pthread_setschedparam(pthread_self(), SCHED_FIFO, &param);

	wav_t *wav = wav_load(sFile);
	if (wav==nullptr) { g_running = false; return; };

	int 	 nTx 	 = std::min(wav_channels(wav),(int)out.tx());
	uint64_t nPeriod = 0;
	int      nSample = 0;
	


    while (g_running)                                   // Loop to wait for DEP timer and then
    {                                                   // pull audio from the stretch
		int64_t nPeriod = out.wait(20);	
		if (nPeriod==0) { Warning("RESETTING IN OUTPUT LOOP"); out.clear(); continue; };

		unsigned int nTxHead = (unsigned int) (((nPeriod+2)*out.period()) % out.samples());	

		for (int n=0; n<out.period(); n++)
		{
			for (int c=0; c<nTx; c++)	*((int32_t *)out.TX(c)+nTxHead) = 256*256*wav_get(wav,nSample,c);
			nTxHead = (nTxHead+1)%out.samples();
			nSample++;
			if (nSample >= wav_length(wav)) { nSample=0; if (nLoops>0) nLoops--; if (nLoops==0) break; };
		}
    }
	g_running = false;
	wav_destroy(wav);
}

int main(int argc, char * argv[])
{
	printf("DA Player - DAES67 Dante AES67 Player\n");
	// PARSE COMMAND LINE OPTIONS
	while (argc>1)
	{
		argv++; argc--;		// Skip executable
		if (*argv[0]=='-') switch (tolower(argv[0][1]))
		{
			case 'n' : argv++; argc--; if (!argc) break; sscanf(argv[0],"%d",&nLoops); break;  	
			case 'g' : argv++; argc--; if (!argc) break; sscanf(argv[0],"%d",&ndB); break;  	
			default: printf("Argument Error : Usage  \ndepplayer  [ -n loops | -g gain_dB  ] file.wav\n"
			                "    loops   Number of loops to play -1 or 1 .. N  default -1 (continuous)\n"
							"    gain_db Gain to apply in dB     -inf to +20   default -20\n"); exit(0);
		}
		else { sFile=argv[0]; break; };
		if (ndB>20) ndB = 20;

	}

	signal(SIGINT, sig_handler);
	std::thread *pthread = new std::thread(output);
	pthread->join();

	while(g_running)
	{
		usleep(200000);
	}
	usleep(50000);
	return 0;
}

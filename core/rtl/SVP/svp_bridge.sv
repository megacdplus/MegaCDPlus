// SVP dentro del core Mega-CD. Programa, ROM y DRAM (512 KB; 128 KB en los juegos
// originales) van por un solo puerto de la SDRAM. Todo en clk_sys.
module svp_bridge
(
	input             clk,
	input             reset,      // incluye "sin SVP"
	input             legacy,     // 1: Virtua Racing original; 0: cartucho con firma SVP+

	input      [23:1] va,
	input      [15:0] di,
	input             rnw, lds_n, uds_n, asel_n, ce0_n,
	input             dma,
	input             reg_sel,    // $A15000-$A1500F

	output            win,        // ventana de DRAM: el cartucho no debe contestar
	output            dtack,
	output     [15:0] dout,

	output reg [24:1] mem_a,
	output reg [15:0] mem_di,
	output reg        mem_rd, mem_wrl, mem_wrh,
	input      [15:0] mem_do,
	input             mem_busy,
	output            dma_old     // el DMA va una palabra por detras
);

wire [15:0] memcfg;
assign win = ~reset & ~ce0_n & ~memcfg[13] & (va[21:19] == 3'b110 || va[21:16] == 6'h39 || va[21:16] == 6'h3a);
wire   win_req = win & ~asel_n & (~lds_n | ~uds_n);

// En el SVP original el DMA lee una palabra por detras
// $A1500A bit 13: ventana escondida, manda el cartucho
assign      dma_old = legacy | memcfg[12];
wire [18:1] a  = va[18:1] - (dma_old & dma);
wire [18:1] t0 = va[21:16] == 6'h39 ? {3'b000,a[15:13],a[6:2],a[12:7],a[1]} :
                 va[21:16] == 6'h3a ? {3'b000,a[15:12],a[5:2],a[11:6],a[1]} : a;
wire  [2:0] prog_ram;  // el programa esta en la RAM propia: {si, MB}
wire  [3:0] ram_bk = 4'd10 + (prog_ram[2] ? prog_ram[1:0] : memcfg[1:0]);
wire        page   = memcfg[11] & (va[21:19] == 3'b110);
wire  [3:0] page_bk = 4'd10 + memcfg[10:9];
wire [18:1] target = {t0[18:17] & {2{~legacy}}, t0[16:1]};

wire [21:1] rom_a;
wire        rom_req, plus_dram, plus_we, plus_lock;
wire [15:0] plus_do, reg_do;
wire        reg_dtack_n;
reg         rom_ack = 0, rom_req_l = 0;
reg  [15:0] rom_di, win_do;
reg         win_ack = 0, who = 0, pend = 0;
// DMA: tras cada palabra se pide ya la siguiente. Asi la copia va al ritmo del
// VDP aunque el SVP este usando la memoria.
reg         pf_ok = 0, pf_want = 0, pf_run = 0, wreq = 0;
reg   [5:0] pf_t = 0;      // una palabra adelantada solo vale un momento
reg  [24:1] pf_a;
reg  [15:0] pf_d;
wire [24:1] win_a  = page ? {1'b0, page_bk, memcfg[8], target} : {6'b010010, target};
wire        pf_dma = dma & rnw & (va[21:19] == 3'b110);
wire        pf_hit = pf_ok & pf_dma & (pf_a == win_a);
reg   [1:0] st = 0;

always @(posedge clk) begin
	if(asel_n) win_ack <= 0;
	wreq <= win_req & ~win_ack;
	if(wreq & win_req & ~win_ack & pf_hit) begin
		win_do  <= pf_d;
		win_ack <= 1;
		pf_ok   <= 0;
		pf_want <= 1;
		pf_a    <= pf_a + 1'd1;
	end
	else if(pf_ok) begin
		pf_t <= pf_t + 1'd1;
		if(&pf_t) pf_ok <= 0;
	end
	case(st)
	0:	begin
			pend <= win_req & ~win_ack;   // un ciclo para que se asiente la direccion
			if(pend & win_req & ~win_ack & ~pf_hit & (rnw | ~plus_lock)) begin
				pf_ok   <= 0;
				pf_want <= 0;
				pf_run  <= 0;
				who     <= 1;
				mem_a   <= win_a;
				mem_di  <= di;
				mem_rd  <= rnw;
				mem_wrl <= ~rnw & ~lds_n;
				mem_wrh <= ~rnw & ~uds_n;
				st      <= 1;
			end
			else if(pf_want & ~(win_req & ~win_ack)) begin
				pf_want <= 0;
				pf_run  <= 1;
				who     <= 1;
				mem_a   <= pf_a;
				mem_rd  <= 1;
				mem_wrl <= 0;
				mem_wrh <= 0;
				st      <= 1;
			end
			else if((rom_req != rom_ack) & ~(win_req & ~win_ack & pf_dma)) begin
				pf_run    <= 0;
				who       <= 0;
				rom_req_l <= rom_req;
				mem_a     <= ~plus_dram ? {3'b000, rom_a} :
				             rom_a[21]  ? {1'b0, ram_bk, rom_a[19:1]} : {6'b010010, rom_a[18:1]};
				mem_di    <= plus_do;
				mem_rd    <= ~plus_we;
				mem_wrl   <= plus_we;
				mem_wrh   <= plus_we;
				st        <= 1;
			end
		end
	1:	if(mem_busy) begin
			{mem_rd, mem_wrl, mem_wrh} <= 0;
			st <= 2;
		end
	2:	if(~mem_busy) begin
			if(pf_run) begin
				pf_d   <= mem_do;
				pf_ok  <= 1;
				pf_t   <= 0;
				pf_run <= 0;
			end
			else if(who) begin
				win_do  <= mem_do;
				win_ack <= ~asel_n;
				pf_want <= pf_dma;
				pf_a    <= mem_a + 1'd1;
			end
			else begin
				rom_di  <= mem_do;
				rom_ack <= rom_req_l;
			end
			pend <= 0;
			st   <= 0;
		end
	default: st <= 0;
	endcase
	if(reset) {pf_ok, pf_want} <= 0;
end

reg ce;
always @(posedge clk) ce <= ~reset & ~ce;

// Una escritura solo en la mitad alta se contesta, pero solo vale en $A15008
wire reg_ok  = rnw | ~lds_n | (~uds_n & ~legacy & va[3:2] == 2'd2);
wire reg_bus = reg_sel & reg_ok;

SVP svp
(
	.CLK(clk),
	.CE(ce),
	.RST_N(~reset),
	.ENABLE(1),
	.SVP_PLUS(1),
	.LEGACY(legacy),
	.BUS_WORD(~lds_n & ~uds_n),
	.BUS_A(va),
	.BUS_DO(reg_do),
	.BUS_DI(di),
	.BUS_SEL(reg_bus),
	.BUS_RNW(rnw),
	.BUS_DTACK_N(reg_dtack_n),
	.DMA_ACTIVE(0),
	.ROM_A(rom_a),
	.ROM_DI(rom_di),
	.ROM_REQ(rom_req),
	.ROM_ACK(rom_ack),
	.PLUS_DRAM(plus_dram),
	.PLUS_WE(plus_we),
	.PLUS_LOCK(plus_lock),
	.PROG_RAM(prog_ram),
	.PLUS_DO(plus_do),
	.MEM_CFG(memcfg),
	.DRAM_A(),
	.DRAM_DI(0),
	.DRAM_DO(),
	.DRAM_WE()
);

assign dtack = win_ack | (reg_sel & (~reg_ok | ~reg_dtack_n));
assign dout  = win_ack ? win_do : reg_do;

endmodule

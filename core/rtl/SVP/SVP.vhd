library STD;
use STD.TEXTIO.ALL;
library IEEE;
use IEEE.STD_LOGIC_1164.ALL;
use IEEE.NUMERIC_STD.ALL;
use IEEE.STD_LOGIC_UNSIGNED.ALL;
use IEEE.STD_LOGIC_TEXTIO.all;

entity SVP is
	port(
		CLK			: in std_logic;
		CE				: in std_logic;
		RST_N			: in std_logic;
		ENABLE		: in std_logic;
		SVP_PLUS		: in std_logic;
		LEGACY		: in std_logic := '0'; -- juego original: arranca solo, sin $A15008
		BUS_WORD		: in std_logic;
		
		BUS_A			: in std_logic_vector(23 downto 1);
		BUS_DO		: out std_logic_vector(15 downto 0);
		BUS_DI		: in std_logic_vector(15 downto 0);
		BUS_SEL		: in std_logic;
		BUS_RNW		: in std_logic;
		BUS_DTACK_N	: out std_logic;
		DMA_ACTIVE	: in std_logic;
		
		ROM_A			: out std_logic_vector(21 downto 1);
		ROM_DI		: in std_logic_vector(15 downto 0);
		ROM_REQ		: out std_logic;
		ROM_ACK		: in std_logic;
		PLUS_DRAM	: out std_logic;
		PLUS_WE		: out std_logic;
		PLUS_LOCK	: out std_logic;
		PROG_RAM		: out std_logic_vector(2 downto 0);
		MEM_CFG		: out std_logic_vector(15 downto 0); -- $A1500A
		PLUS_DO		: out std_logic_vector(15 downto 0);
		
		DRAM_A		: out std_logic_vector(16 downto 1);		
		DRAM_DI		: in std_logic_vector(15 downto 0);
		DRAM_DO		: out std_logic_vector(15 downto 0);
		DRAM_WE		: out std_logic
	);
end SVP;

architecture rtl of SVP is

	signal EN				: std_logic;
	
	--SSP ports
	signal SSP_PA 			: std_logic_vector(15 downto 0);
	signal SSP_PDI 		: std_logic_vector(15 downto 0);
	signal SSP_SS 			: std_logic;
	signal SSP_EA 			: std_logic_vector(2 downto 0);
	signal SSP_EXTI 		: std_logic_vector(15 downto 0);
	signal SSP_EXTO 		: std_logic_vector(15 downto 0);
	signal SSP_ESB 		: std_logic;
	signal SSP_R_NW 		: std_logic;
	signal SSP_USR01 		: std_logic_vector(1 downto 0);
	signal SSP_ST56 		: std_logic_vector(1 downto 0);
	signal SSP_BL_WR 		: std_logic;
	signal SSP_BL_RD 		: std_logic;
	
	--PMARs
	type PMAR_r is record
		MA		: std_logic_vector(31 downto 0);		--Mode/Address
		DATA	: std_logic_vector(15 downto 0);		--Read/Write data
		CD		: std_logic_vector(15 downto 0);		--Custom displacement
	end record;
	type PMARs_t is array (0 to 15) of PMAR_r;
	signal PMARS 			: PMARs_t;
	signal PMAR_SET 		: std_logic;
	signal PMAR_NUM 		: unsigned(3 downto 0);
	signal PMC 				: std_logic_vector(31 downto 0);
	signal PMC_SEL 		: std_logic;
	
	--I/O
	signal DTACK_N 		: std_logic;
	signal XCM 				: std_logic_vector(15 downto 0);
	signal XST 				: std_logic_vector(15 downto 0);
	signal CA 				: std_logic;
	signal SA 				: std_logic;
	signal HALT 			: std_logic;
	signal PROG_BANK     : std_logic_vector(4 downto 0);
	signal PROG_OWN      : std_logic; -- programa en la RAM propia
	signal SPEED         : std_logic_vector(1 downto 0);
	-- $A1500A: 1-0 banco de 1 MB de RAM propia; 4 mitad alta de la ROM;
	-- 12 DMA con una palabra de retraso, como el cartucho original;
	-- 11 y 10-8 pagina de 512 KB que ve el 68000 en $300000.
	signal MEMCFG        : std_logic_vector(15 downto 0);
	signal EXT_USE       : std_logic;
	signal OVL_OK        : std_logic;
	signal RUN, RESTART  : std_logic;
	signal SSP_RST_N     : std_logic;
	signal DRAINED       : std_logic;
	
	--Memory controller
	type MemAccessState_t is (
		MAS_IDLE,
		MAS_PROM_RD,
		MAS_ROM_RD,
		MAS_PLUS_RD,
		MAS_PLUS_RMW,
		MAS_PLUS_WR,
		MAS_DRAM_RD,
		MAS_DRAM_WR,
		MAS_IRAM_RD,
		MAS_IRAM_WR
	);
	signal MAS 				: MemAccessState_t;
	signal MEM_ADDR 		: std_logic_vector(20 downto 0);
	signal ROM_ADDR 		: std_logic_vector(20 downto 0);
	signal PLUS_WDATA    : std_logic_vector(15 downto 0);
	signal RMW_LOCK      : std_logic;
	signal ROM_DATA 		: std_logic_vector(15 downto 0);
	signal DRAM_ADDR 		: std_logic_vector(15 downto 0);
	signal SSP_WAIT 		: std_logic;
	signal SSP_ACTIVE 	: std_logic;
	signal PMAR_ACTIVE	: std_logic; 
	signal IRAM_SEL 		: std_logic;
	signal MA_ROM_REQ 	: std_logic;
	signal MEM_WAIT 		: std_logic; 
	signal DRAM_GEN_REQ 	: std_logic; 
	signal DRAM_GEN_ADDR : std_logic_vector(15 downto 0);
	signal DRAM_GEN_DAT 	: std_logic_vector(15 downto 0);
	signal DRAM_GEN_WAIT : std_logic; 
	signal DRAM_GEN_WE 	: std_logic; 

	-- Direct mapped, one word per line. Bank changes always invalidate
	-- the whole cache, so only PC(15:9) is needed as a tag.
	type cache_t is array (0 to 511) of std_logic_vector(22 downto 0);
	signal CACHE_RAM : cache_t;
	attribute ramstyle : string;
	attribute ramstyle of CACHE_RAM : signal is "M10K";
	signal CACHE_Q : std_logic_vector(22 downto 0);
	signal CACHE_VALID : std_logic_vector(511 downto 0);
	signal CACHE_VALID_Q : std_logic;
	signal VALID_CUR, VALID_SEQ, FETCH_SEQ_Q : std_logic;

	-- Busqueda adelantada (solo Plus). Cada ciclo se lee la palabra que hara
	-- falta despues: PC+1 si el SSP avanza, o la actual si espera. Junto al
	-- dato se guarda su direccion. El SSP solo avanza si coincide con la que
	-- pide, asi que un salto o un acceso indirecto cuesta un ciclo mas.
	-- Movimiento entre dos registros externos (ld pmc,pm4): dos pasos.
	signal XX, XX_PH, XX_RD, SSP_RUN : std_logic;
	signal XX_SRC, XX_DST, CORE_EA : std_logic_vector(2 downto 0);
	signal CORE_ESB, CORE_RNW : std_logic;
	signal XX_DATA, CORE_EXTI : std_logic_vector(15 downto 0);
	signal SSP_PC       : std_logic_vector(15 downto 0);
	signal PC_SEQ       : std_logic_vector(15 downto 0);
	signal FETCH_ADDR   : std_logic_vector(15 downto 0);
	signal FETCH_ADDR_Q : std_logic_vector(15 downto 0);
	signal FETCH_OK     : std_logic;
	signal FETCH_MATCH  : std_logic;
	signal CACHE_HIT    : std_logic;
	signal PLUS_IDLE    : std_logic;
	signal PLUS_READY   : std_logic;
	signal CACHE_FILL : std_logic;
	
	--IRAM
	signal IRAM_ADDR 		: std_logic_vector(9 downto 0);
	signal IRAM_D 			: std_logic_vector(15 downto 0);
	signal IRAM_WE 		: std_logic;
	signal IRAM_Q 			: std_logic_vector(15 downto 0);
	
	impure function GetNextMA(pmar: PMAR_r) return std_logic_vector is
		variable displ: std_logic_vector(15 downto 0); 
		variable temp: std_logic_vector(19 downto 0); 
		variable res: std_logic_vector(31 downto 0); 
	begin
		case pmar.MA(29 downto 27) is
			when "001" => 	displ := x"0001";
			when "010" => 	displ := x"0002";
			when "011" => 	displ := x"0004";
			when "100" => 	displ := x"0008";
			when "101" => 	displ := x"0010";
			when "110" => 	displ := x"0020";
			when "111" => 	displ := pmar.CD;
			when others => displ := x"0000";
		end case;
		if pmar.MA(30) = '0' then
			if pmar.MA(31) = '0' then
				temp := std_logic_vector(unsigned(pmar.MA(19 downto 0)) + unsigned(displ));
			else
				temp := std_logic_vector(unsigned(pmar.MA(19 downto 0)) - unsigned(displ));
			end if;
		else
			if pmar.MA(0) = '0' then
				temp := std_logic_vector(unsigned(pmar.MA(19 downto 0)) + 1);
			else
				temp := std_logic_vector(unsigned(pmar.MA(19 downto 0)) + 31);
			end if;
		end if;
		
		res := pmar.MA(31 downto 20) & temp;
		return res;
	end function;
	
	impure function OverWrite(pmar: PMAR_r; old: std_logic_vector(15 downto 0)) return std_logic_vector is
		variable res: std_logic_vector(15 downto 0); 
	begin
		res := old;
		if pmar.DATA(3 downto 0) /= x"0" or pmar.MA(26) = '0' then
			res(3 downto 0) := pmar.DATA(3 downto 0);
		end if;
		if pmar.DATA(7 downto 4) /= x"0" or pmar.MA(26) = '0' then
			res(7 downto 4) := pmar.DATA(7 downto 4);
		end if;
		if pmar.DATA(11 downto 8) /= x"0" or pmar.MA(26) = '0' then
			res(11 downto 8) := pmar.DATA(11 downto 8);
		end if;
		if pmar.DATA(15 downto 12) /= x"0" or pmar.MA(26) = '0' then
			res(15 downto 12) := pmar.DATA(15 downto 12);
		end if;

		return res;
	end function;

begin

	-- Codigo de velocidad 0: ritmo original (CE alterno). Otro codigo: un
	-- paso por ciclo de CLK. El SSP ya se analiza a ciclo completo, sin
	-- multiciclos. Sin firma Plus todo sigue el camino original.
	-- Stop the SSP immediately but finish any outstanding PMAR/ROM
	-- transfer before resetting the memory sequencer.
	SSP_RST_N <= RST_N and (not SVP_PLUS or ((RUN or LEGACY) and not RESTART));
	DRAINED <= '1' when MAS = MAS_IDLE and PMAR_ACTIVE = '0' else '0';
	EN <= ENABLE and (CE or (SVP_PLUS and (SPEED(0) or SPEED(1)))) and SSP_RST_N;
	
	IRAM_SEL <= '1' when SSP_PA(15 downto 10) = "000000" else '0';
	
	PLUS_IDLE <= '1' when MAS = MAS_IDLE and PMAR_ACTIVE = '0' else '0';
	FETCH_MATCH <= '1' when FETCH_OK = '1' and FETCH_ADDR_Q = SSP_PA else '0';
	CACHE_HIT <= '1' when CACHE_VALID_Q = '1' and CACHE_Q(22 downto 16) = SSP_PA(15 downto 9) else '0';
	-- Velocidad 2: el SSP sigue mientras se atiende un acceso a la memoria
	-- externa, salvo que la instruccion use un registro externo.
	OVL_OK <= '1' when SPEED(1) = '1' and EXT_USE = '0' and
		(MAS = MAS_ROM_RD or MAS = MAS_PLUS_RD or MAS = MAS_PLUS_RMW or MAS = MAS_PLUS_WR) else '0';
	PLUS_READY <= (PLUS_IDLE or OVL_OK) and FETCH_MATCH and (IRAM_SEL or CACHE_HIT);
	SSP_WAIT <= not PLUS_READY when SVP_PLUS = '1' else
	            '1' when MAS /= MAS_IDLE else '0';
	
	SSP_PDI <= IRAM_Q when IRAM_SEL = '1' else CACHE_Q(15 downto 0) when SVP_PLUS = '1' else ROM_DATA;
	SSP_RUN <= EN and not SSP_WAIT and not HALT;
	-- Primer paso: se lee el origen con el SSP parado. Segundo: se escribe.
	XX_RD <= SSP_RUN and XX and not XX_PH and SVP_PLUS;
	SSP_SS <= SSP_RUN and not XX_RD;
	SSP_EA <= XX_SRC when XX = '1' and XX_PH = '0' and SVP_PLUS = '1' else
	          XX_DST when XX = '1' and SVP_PLUS = '1' else CORE_EA;
	SSP_ESB <= CORE_ESB or XX_RD;
	SSP_R_NW <= CORE_RNW or XX_RD;
	CORE_EXTI <= XX_DATA when XX_PH = '1' else SSP_EXTI;
	process(CLK)
	begin
		if rising_edge(CLK) then
			if SSP_RST_N = '0' or SSP_SS = '1' then
				XX_PH <= '0';
			elsif XX_RD = '1' then
				XX_PH <= '1';
				XX_DATA <= SSP_EXTI;
			end if;
		end if;
	end process;
	
	PC_SEQ <= std_logic_vector(unsigned(SSP_PC) + 1);
	FETCH_ADDR <= PC_SEQ when SVP_PLUS = '1' and SSP_SS = '1' else SSP_PA;
	SSP_USR01 <= "00";
	
	SSP160x : entity work.SSP160x
	port map(
		CLK		=> CLK,
		RST_N		=> SSP_RST_N,
		ENABLE	=> ENABLE,
		SS			=> SSP_SS,
		
		PA			=> SSP_PA,		
		PC_OUT	=> SSP_PC,
		PDI		=> SSP_PDI,
		
		EA			=> CORE_EA,
		EXTI		=> CORE_EXTI,
		EXTO		=> SSP_EXTO,
		ESB		=> CORE_ESB,
		EXT_EXT	=> XX,
		EA_SRC	=> XX_SRC,
		EA_DST	=> XX_DST,
		EXT_USE		=> EXT_USE,
		R_NW		=> CORE_RNW,
		
		USR01		=> SSP_USR01,
		ST56		=> SSP_ST56,
		
		BLIND_RD	=> SSP_BL_RD,
		BLIND_WR	=> SSP_BL_WR
	);
	
	--I/O
	process(CLK, RST_N)
	variable ADDR_TEMP : std_logic_vector(16 downto 1);
	begin
		if RST_N = '0' then
			PMC_SEL <= '0';
			XST <= (others => '0');
			SA <= '0';
			CA <= '0';
			DTACK_N <= '1';
			BUS_DO <= (others => '0');
			HALT <= '0';
			PROG_BANK <= (others => '0');
			PROG_OWN <= '0';
			SPEED <= "00";
			MEMCFG <= (others => '0');
			RUN <= '0';
			RESTART <= '0';
			DRAM_GEN_REQ <= '0';
		elsif rising_edge(CLK) then
			if ENABLE = '1' then
				if RESTART = '1' and DRAINED = '1' then
					RESTART <= '0';
				end if;
				if SVP_PLUS = '1' and SSP_RST_N = '0' then
					PMC_SEL <= '0';
				end if;
				if SSP_ESB = '1' and EN = '1' then
					if SSP_R_NW = '0' then
						case SSP_EA is
							when "011" => 
								if SSP_ST56(1) = '0' then
									XST <= SSP_EXTO;
									SA <= '1';
								end if;
							when "110" => 
								PMC_SEL <= not PMC_SEL;
							when others => null;
						end case; 
					else
						case SSP_EA is
							when "000" =>
								if SSP_ST56(0) = '0' then
									CA <= '0';
								end if;
							when "110" => 
								PMC_SEL <= not PMC_SEL;
							when "111" => 
								if SSP_BL_RD = '1' then
									PMC_SEL <= '0';
								end if;
							when others =>null;
						end case; 
					end if;
				end if;
			
				if BUS_SEL = '0' then
					DTACK_N <= '1';
				elsif BUS_SEL = '1' and DTACK_N = '1' then
					if BUS_A(23 downto 4) = x"A1500" then
						if BUS_RNW = '0' then
							case BUS_A(3 downto 1) is
								when "000" | "001" =>
									XST <= BUS_DI;
									if BUS_DI /= x"0000" then
										CA <= '1';
									end if;
								when "011" => 
									if BUS_DI(3 downto 0) = x"A" then
										HALT <= '1';
									else
										HALT <= '0';
									end if;
								when "100" => -- $A15008, word writes only
									if SVP_PLUS = '1' and LEGACY = '0' and BUS_WORD = '1' then
										PROG_BANK <= BUS_DI(4 downto 0);
										PROG_OWN <= BUS_DI(10);
										SPEED <= BUS_DI(9 downto 8);
										RUN <= BUS_DI(15);
										RESTART <= '1';
										-- El reinicio tambien quita la parada de $A15006.
										HALT <= '0';
									end if;
								when "101" => -- $A1500A, word writes only
									if SVP_PLUS = '1' and LEGACY = '0' and BUS_WORD = '1' then
										MEMCFG <= "00" & BUS_DI(13) & BUS_DI(12) & BUS_DI(11 downto 8) & "000" & BUS_DI(4) & "00" & BUS_DI(1 downto 0);
									end if;
								when others =>
							end case; 
						else
							case BUS_A(3 downto 1) is
								when "000" | "001" =>
									BUS_DO <= XST;
								when "010" =>
									BUS_DO <= "00000000000000" & CA & SA;
									-- The read clears SA, except on the clock the SSP writes XST: that write sets SA
									-- above, and this later assignment would otherwise discard it.
									if not (SSP_ESB = '1' and EN = '1' and SSP_R_NW = '0' and SSP_EA = "011" and SSP_ST56(1) = '0') then
										SA <= '0';
									end if;
								when "101" =>
									BUS_DO <= MEMCFG;
								when "111" => -- version
									if LEGACY = '0' then
										BUS_DO <= x"0142";
									else
										BUS_DO <= (others => '0');
									end if;
								when others =>
									BUS_DO <= (others => '0');
							end case; 
						end if;
						DTACK_N <= '0';
					-- Plus handles these windows at clk_ram in cartridge.sv.
					elsif SVP_PLUS = '0' and (BUS_A(23 downto 19) = "00110" or 	--300000-37FFFF SVP DRAM (+mirrors)
							BUS_A(23 downto 16) = x"39" or 		--390000-39FFFF SVP DRAM cell arrange 1
							BUS_A(23 downto 16) = x"3A") then 	--3A0000-3AFFFF SVP DRAM cell arrange 2
						if DRAM_GEN_REQ = '0' and MAS /= MAS_DRAM_RD and MAS /= MAS_DRAM_WR then
							DRAM_GEN_REQ <= '1';
							if DMA_ACTIVE = '0' then
								ADDR_TEMP := BUS_A(16 downto 1);
							else
								ADDR_TEMP := std_logic_vector( unsigned(BUS_A(16 downto 1)) - 1 );
							end if;
							if BUS_A(23 downto 16) = x"39" then
								DRAM_GEN_ADDR <= "0" & ADDR_TEMP(15 downto 13) & ADDR_TEMP(6 downto 2) & ADDR_TEMP(12 downto 7) & ADDR_TEMP(1);
							elsif BUS_A(23 downto 16) = x"3A" then
								DRAM_GEN_ADDR <= "0" & ADDR_TEMP(15 downto 12) & ADDR_TEMP(5 downto 2) & ADDR_TEMP(11 downto 6) & ADDR_TEMP(1);
							else
								DRAM_GEN_ADDR <= ADDR_TEMP;
							end if;
							DRAM_GEN_WE <= not BUS_RNW;
							DRAM_GEN_DAT <= BUS_DI;
							DRAM_GEN_WAIT <= '1';
						elsif DRAM_GEN_REQ = '1' then
							DRAM_GEN_WAIT <= '0';
							if DRAM_GEN_WAIT = '0' then
								if BUS_RNW = '1' then
									BUS_DO <= DRAM_DI;
								end if;
								DTACK_N <= '0';
								DRAM_GEN_REQ <= '0';
							end if;
						end if;
					end if;
				end if;
			end if;
		end if;
	end process;
	
	BUS_DTACK_N <= DTACK_N;
	
	process(SSP_EA, SSP_ST56, PMARS, PMC_SEL, PMC, XST, CA, SA)
	begin
		case SSP_EA is
			when "000" =>
				if SSP_ST56(0) = '0' then
					SSP_EXTI <= "00000000000000" & CA & SA;
				else
					SSP_EXTI <= PMARS(0+8).DATA;
				end if;
			when "001" =>
				if SSP_ST56(0) = '0' then
					SSP_EXTI <= (others => '0');
				else
					SSP_EXTI <= PMARS(1+8).DATA;
				end if;
			when "010" =>
				if SSP_ST56(1) = '0' then
					SSP_EXTI <= (others => '0');
				else
					SSP_EXTI <= PMARS(2+8).DATA;
				end if;
			when "011" => 
				if SSP_ST56(1) = '0' then
					SSP_EXTI <= XST;
				else
					SSP_EXTI <= PMARS(3+8).DATA;
				end if;
			when "100" =>
				SSP_EXTI <= PMARS(4+8).DATA;
			when "101" =>
				SSP_EXTI <= (others => '0');
			when "110" => 
				if PMC_SEL = '0' then
					SSP_EXTI <= PMC(15 downto 0);
				else
					SSP_EXTI <= PMC(11 downto 8) & PMC(15 downto 12) & PMC(3 downto 0) & PMC(7 downto 4);
				end if;
			when others =>
				SSP_EXTI <= (others => '0');
		end case; 
	end process;
	
	
	-- Synchronous M10K read, separate validity bits for one-cycle flush.
	-- Never write the data RAM on a cancelled fetch or a PMAR read.
	CACHE_FILL <= '1' when SVP_PLUS = '1' and SSP_RST_N = '1' and
		MAS = MAS_PROM_RD and MA_ROM_REQ = ROM_ACK else '0';
	process(CLK)
	begin
		if rising_edge(CLK) then
			CACHE_Q <= CACHE_RAM(to_integer(unsigned(FETCH_ADDR(8 downto 0))));
			if CACHE_FILL = '1' then
				CACHE_RAM(to_integer(unsigned(SSP_PA(8 downto 0)))) <= SSP_PA(15 downto 9) & ROM_DI;
			end if;
		end if;
	end process;

	process(CLK)
	begin
		if rising_edge(CLK) then
			-- Dos lecturas de validez y seleccion despues, para que SSP_SS no
			-- tenga que atravesar el selector de 512 entradas.
			VALID_CUR <= CACHE_VALID(to_integer(unsigned(SSP_PA(8 downto 0))));
			VALID_SEQ <= CACHE_VALID(to_integer(unsigned(PC_SEQ(8 downto 0))));
			FETCH_SEQ_Q <= SSP_SS;
			FETCH_ADDR_Q <= FETCH_ADDR;
			-- Se repite la lectura tras un vaciado, un relleno o un uso de la
			-- IRAM por un PMAR: ese ciclo no leyo la palabra pedida.
			if SSP_RST_N = '0' or CACHE_FILL = '1' or MAS = MAS_IRAM_RD or MAS = MAS_IRAM_WR then
				FETCH_OK <= '0';
			else
				FETCH_OK <= SVP_PLUS;
			end if;
			if SSP_RST_N = '0' then
				CACHE_VALID <= (others => '0');
			elsif CACHE_FILL = '1' then
				CACHE_VALID(to_integer(unsigned(SSP_PA(8 downto 0)))) <= '1';
			end if;
		end if;
	end process;
	CACHE_VALID_Q <= VALID_SEQ when FETCH_SEQ_Q = '1' else VALID_CUR;

	--PMARs
	process(CLK, RST_N)
	variable NEW_MA : std_logic_vector(31 downto 0); 
	procedure reset_sequencer is
		begin
			PMC <= (others => '0');
			PMARS <= (others => ((others => '0'),(others => '0'),(others => '0')));
			PMAR_SET <= '0';
			MAS <= MAS_IDLE;
			PMAR_NUM <= (others => '0');
			RMW_LOCK <= '0';
			ROM_DATA <= (others => '0');
			SSP_ACTIVE <= '1';
			PMAR_ACTIVE <= '0';
			MEM_WAIT <= '0';
		end procedure;
	begin
		if RST_N = '0' then
			reset_sequencer;
			MA_ROM_REQ <= '0';
		elsif rising_edge(CLK) then
			if SVP_PLUS = '1' and SSP_RST_N = '0' and DRAINED = '1' then
				-- Keep the physical request toggle matched to the last ACK.
				reset_sequencer;
			elsif EN = '1' and (SVP_PLUS = '0' or SSP_RUN = '1') then
				SSP_ACTIVE <= '1';
				if SSP_ESB = '1' then
					if (SSP_ST56(0) = '1' and SSP_EA(2 downto 1) = "00") or 
						(SSP_ST56(1) = '1' and SSP_EA(2 downto 1) = "01") or 
						SSP_EA = "100" then			--set PMAR
						if ((SSP_BL_WR = '1' and SSP_R_NW = '0') or (SSP_BL_RD = '1' and SSP_R_NW = '1')) and PMAR_SET = '0' then
							PMARS(to_integer(unsigned(SSP_R_NW & SSP_EA))).MA <= PMC;
							if SSP_R_NW = '1' then
								PMAR_ACTIVE <= '1';
							end if;
							MEM_ADDR <= PMC(20 downto 0);
							PMAR_NUM <= unsigned(SSP_R_NW & SSP_EA);
							PMAR_SET <= '1';
						else
							NEW_MA := GetNextMA(PMARS(to_integer(unsigned(SSP_R_NW & SSP_EA))));
							if SSP_R_NW = '1' then
								MEM_ADDR <= NEW_MA(20 downto 0);
							else
								PMARS(to_integer(unsigned(SSP_R_NW & SSP_EA))).DATA <= SSP_EXTO;
								MEM_ADDR <= PMARS(to_integer(unsigned(SSP_R_NW & SSP_EA))).MA(20 downto 0);
							end if;
							PMARS(to_integer(unsigned(SSP_R_NW & SSP_EA))).MA <= NEW_MA;
							PMC <= NEW_MA;
							
							PMAR_NUM <= unsigned(SSP_R_NW & SSP_EA);
							PMAR_ACTIVE <= '1';
						end if;
					elsif SSP_EA = "110" then		--set PMC
						if SSP_R_NW = '0' then
							if PMC_SEL = '0' then
								PMC(15 downto 0) <= SSP_EXTO;
							else
								PMC(31 downto 16) <= SSP_EXTO;
							end if;
							PMAR_SET <= '0';
						end if;
					elsif SSP_EA = "111" then		--set custom displacement
						if SSP_R_NW = '1' and SSP_BL_RD = '1' then
							PMARS(to_integer(PMAR_NUM)).CD <= PMC(15 downto 0);
						end if;
					end if;
				end if;
			end if;
			
			case MAS is
				when MAS_IDLE =>
					if PMAR_ACTIVE = '1' then
						if MEM_ADDR(20) = '0' then								--ROM 000000-1FFFFF (000000-0FFFFF)
							if PMAR_NUM(3) = '1' then
								MA_ROM_REQ <= not ROM_ACK;
								ROM_ADDR <= MEMCFG(4) & MEM_ADDR(19 downto 0);
								MAS <= MAS_ROM_RD;
							end if;
							PMAR_ACTIVE <= '0';
						elsif SVP_PLUS = '1' and (MEM_ADDR(20 downto 18) = "110" or
							(MEM_ADDR(20 downto 19) = "10" and LEGACY = '0')) then
							-- $180000: 512 KB comunes; $100000: 1 MB propio (bit 20 = '1')
							ROM_ADDR <= (not MEM_ADDR(19)) & '0' & (MEM_ADDR(18) and not MEM_ADDR(19)) & MEM_ADDR(17 downto 0);
							MA_ROM_REQ <= not ROM_ACK;
							if PMAR_NUM(3) = '1' then
								MAS <= MAS_PLUS_RD;
							elsif PMARS(to_integer(PMAR_NUM)).MA(26) = '1' then
								RMW_LOCK <= '1';
								MAS <= MAS_PLUS_RMW;
							else
								PLUS_WDATA <= PMARS(to_integer(PMAR_NUM)).DATA;
								MAS <= MAS_PLUS_WR;
							end if;
						elsif MEM_ADDR(20 downto 16) = "11000" then		--legacy DRAM
							DRAM_ADDR <= MEM_ADDR(15 downto 0);
							if PMAR_NUM(3) = '1' then
								MAS <= MAS_DRAM_RD;
							else
								MAS <= MAS_DRAM_WR;
							end if;
							MEM_WAIT <= '1';
						elsif MEM_ADDR(20 downto 15) = "111001" then		--IRAM 390000-3907FF (1C8000-1C83FF)
							if PMAR_NUM(3) = '1' then
								MAS <= MAS_IRAM_RD;
								MEM_WAIT <= '1';
							else
								MAS <= MAS_IRAM_WR;
							end if;
						end if;
						PMAR_ACTIVE <= '0';
					elsif SVP_PLUS = '1' and SSP_RST_N = '1' and FETCH_MATCH = '1' and
						IRAM_SEL = '0' and CACHE_HIT = '0' then
						-- Fallo de cache: se rellena y se vuelve a leer.
						if PROG_OWN = '1' then
							ROM_ADDR <= "10" & PROG_BANK(2 downto 0) & SSP_PA;
						else
							ROM_ADDR <= PROG_BANK & SSP_PA;
						end if;
						MA_ROM_REQ <= not ROM_ACK;
						MAS <= MAS_PROM_RD;
					end if;
					
				when MAS_PROM_RD =>
					if MA_ROM_REQ = ROM_ACK then
						ROM_DATA <= ROM_DI;
						MAS <= MAS_IDLE;
						SSP_ACTIVE <= '0';
					end if;
					
				when MAS_ROM_RD | MAS_PLUS_RD =>
					if MA_ROM_REQ = ROM_ACK then
						PMARS(to_integer(PMAR_NUM)).DATA <= ROM_DI;
						MAS <= MAS_IDLE;
					end if;

				when MAS_PLUS_RMW =>
					if MA_ROM_REQ = ROM_ACK then
						PLUS_WDATA <= OverWrite(PMARS(to_integer(PMAR_NUM)), ROM_DI);
						MA_ROM_REQ <= not ROM_ACK;
						MAS <= MAS_PLUS_WR;
					end if;

				when MAS_PLUS_WR =>
					if MA_ROM_REQ = ROM_ACK then
						RMW_LOCK <= '0';
						MAS <= MAS_IDLE;
					end if;
				
				when MAS_DRAM_RD =>
					if DRAM_GEN_REQ = '0' then
						MEM_WAIT <= '0';
						if MEM_WAIT = '0' then
							PMARS(to_integer(PMAR_NUM)).DATA <= DRAM_DI;
							MAS <= MAS_IDLE;
						end if;
					end if;
										
				when MAS_DRAM_WR =>
					if DRAM_GEN_REQ = '0' then
						MEM_WAIT <= '0';
						if MEM_WAIT = '0' then
							MAS <= MAS_IDLE;
						end if;
					end if;
					
				when MAS_IRAM_RD =>
					MEM_WAIT <= '0';
					if MEM_WAIT = '0' then
						PMARS(to_integer(PMAR_NUM)).DATA <= IRAM_Q;
						MAS <= MAS_IDLE;
					end if;	
					
				when MAS_IRAM_WR =>
					MEM_WAIT <= '0';
--					if MEM_WAIT = '0' then
						MAS <= MAS_IDLE;
--					end if;
					
				when others => null;
			end case; 
			
			-- Camino original: sin cache ni lectura adelantada.
			if SVP_PLUS = '0' and ((MAS = MAS_IDLE) or 
				(MAS = MAS_ROM_RD and MA_ROM_REQ = ROM_ACK) or
				(MAS = MAS_DRAM_RD and MEM_WAIT = '0' and DRAM_GEN_REQ = '0') or
				(MAS = MAS_DRAM_WR and MEM_WAIT = '0' and DRAM_GEN_REQ = '0') or
				(MAS = MAS_IRAM_RD and MEM_WAIT = '0') or 
				(MAS = MAS_IRAM_WR)) then-- and MEM_WAIT = '0'
				if PMAR_ACTIVE = '0' and SSP_ACTIVE = '1' and SSP_RST_N = '1' then
					if IRAM_SEL = '0' then
						MA_ROM_REQ <= not ROM_ACK;
						ROM_ADDR <= "00000" & SSP_PA;
						MAS <= MAS_PROM_RD;
					else
						SSP_ACTIVE <= '0';
					end if;
				end if;
			end if;
		end if;
	end process;
	
	ROM_A <= ROM_ADDR;
	ROM_REQ <= MA_ROM_REQ;
	PLUS_DRAM <= '1' when MAS = MAS_PLUS_RD or MAS = MAS_PLUS_RMW or MAS = MAS_PLUS_WR or (MAS = MAS_PROM_RD and PROG_OWN = '1') else '0';
	PLUS_WE <= '1' when MAS = MAS_PLUS_WR else '0';
	PLUS_LOCK <= RMW_LOCK;
	PROG_RAM <= PROG_OWN & PROG_BANK(4 downto 3) when MAS = MAS_PROM_RD and PROG_OWN = '1' else "000";
	MEM_CFG <= MEMCFG;
	PLUS_DO <= PLUS_WDATA;
	
	
	--IRAM
	IRAM_ADDR <= MEM_ADDR(9 downto 0) when MAS = MAS_IRAM_RD or MAS = MAS_IRAM_WR else FETCH_ADDR(9 downto 0);
	IRAM_D <= PMARS(to_integer(PMAR_NUM)).DATA;
	IRAM_WE <= '1' when MAS = MAS_IRAM_WR else '0';
	IRAM : entity work.svp_iram
	port map(
		clock		=> CLK,
		address	=> IRAM_ADDR,
		data		=> IRAM_D,
		wren		=> IRAM_WE,
		q			=> IRAM_Q
	);
	
	--DRAM
	DRAM_A <= DRAM_GEN_ADDR when DRAM_GEN_REQ = '1' else DRAM_ADDR;
	DRAM_DO <= DRAM_GEN_DAT when DRAM_GEN_REQ = '1' else OverWrite(PMARS(to_integer(PMAR_NUM)), DRAM_DI);
	DRAM_WE <= '1' when DRAM_GEN_REQ = '0' and MAS = MAS_DRAM_WR and MEM_WAIT = '0' else
				  '1' when DRAM_GEN_REQ = '1' and DRAM_GEN_WAIT = '0' and DRAM_GEN_WE = '1' else 
				  '0';
	
end rtl;

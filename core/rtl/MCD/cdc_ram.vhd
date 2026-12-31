-- 16 KB CDC buffer in MLABs (frees 16 M10K for the 128 KB VRAM).
-- One 16-bit write port, one 8-bit read port, one cycle latency. Low byte first,
-- as the mixed-width altsyncram it replaces.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity cdc_ram is
	port(
		CLK		: in  std_logic;
		RD_ADDR	: in  std_logic_vector(13 downto 0);
		RD_DATA	: out std_logic_vector(7 downto 0);
		WR_ADDR	: in  std_logic_vector(12 downto 0);
		WR_DATA	: in  std_logic_vector(15 downto 0);
		WR_EN		: in  std_logic
	);
end entity;

architecture rtl of cdc_ram is
	type ram_t is array(0 to 8191) of std_logic_vector(15 downto 0);
	signal ram : ram_t;
	attribute ramstyle : string;
	attribute ramstyle of ram : signal is "MLAB, no_rw_check";
	signal q : std_logic_vector(15 downto 0);
	signal lsb : std_logic;
begin
	process(CLK)
	begin
		if rising_edge(CLK) then
			if WR_EN = '1' then
				ram(to_integer(unsigned(WR_ADDR))) <= WR_DATA;
			end if;
			q <= ram(to_integer(unsigned(RD_ADDR(13 downto 1))));
			lsb <= RD_ADDR(0);
		end if;
	end process;
	RD_DATA <= q(15 downto 8) when lsb = '1' else q(7 downto 0);
end architecture;

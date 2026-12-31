-- IRAM del SVP (1K x 16) en MLAB: el core ya usa casi todos los M10K.
library ieee; use ieee.std_logic_1164.all; use ieee.numeric_std.all;
entity svp_iram is port(clock,wren: in std_logic; address: in std_logic_vector(9 downto 0);
	data: in std_logic_vector(15 downto 0); q: out std_logic_vector(15 downto 0)); end svp_iram;
architecture rtl of svp_iram is
	type t is array(0 to 1023) of std_logic_vector(15 downto 0); signal ram: t;
	attribute ramstyle: string; attribute ramstyle of ram: signal is "MLAB, no_rw_check";
begin
	process(clock) begin if rising_edge(clock) then
		if wren='1' then ram(to_integer(unsigned(address))) <= data; end if;
		q <= ram(to_integer(unsigned(address)));
	end if; end process;
end rtl;

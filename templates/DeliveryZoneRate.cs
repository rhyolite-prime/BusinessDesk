using Abp.Domain.Entities.Auditing;
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class DeliveryZoneRate
    {

        public Guid Id { get; set; }
        public string Name { get; set; }
        public decimal Rate { get; set; }

    }
}

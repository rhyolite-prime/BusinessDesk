using Abp.Domain.Entities.Auditing;
using System;
using System.Collections.Generic;
using System.ComponentModel.DataAnnotations;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace RhyolitePos.Models
{
    public class TaxTable : FullAuditedEntity<Guid>, Abp.Domain.Entities.IMustHaveTenant
    {
        [MaxLength(100)]
        public string Name { get; set; }
        public decimal Rate { get; set; }
        public bool IsPercentage { get; set; }
        public bool IsApplicable { get; set; }
        public int TenantId { get; set; }
    }
}
